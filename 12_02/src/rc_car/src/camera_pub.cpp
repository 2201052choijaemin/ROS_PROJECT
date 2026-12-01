#include <Arduino.h>   // .cpp 에서는 직접 넣어야 함 (.ino 는 자동으로 넣어줌)
// camera_pub (ESP32): 카메라 사진(JPEG)을 ESP32가 직접 ROS 토픽으로 발행 (ESP32-CAM)
//   토픽: /rc_car/image/compressed  (sensor_msgs/CompressedImage, format = "jpeg")
//   HTTP/웹서버 없음 -> 영상도 micro-ROS(Agent)를 통해서만 나감
//   사진 한 장(수십 KB)은 micro-ROS가 1400바이트 조각으로 쪼개서 보내고, Agent가 다시 합쳐줌
//   (micro_ros_arduino 를 MTU 1400 / 출력 history 16 으로 다시 빌드한 라이브러리 필요. 원래는 512 / 4)
//
// 보드: AI Thinker ESP32-CAM / ESP32 코어 2.0.17 / 파티션 Minimal SPIFFS (OTA용)
// 라이브러리: micro_ros_arduino (v2.0.8-jazzy)
// OTA: 호스트명 esp32-cam-ros -> ~/microros_ws/ota/ota_upload.sh 로 무선 업로드

#include <micro_ros_arduino.h>
#include <rcl/rcl.h>
#include <rclc/rclc.h>
#include <rmw_microros/rmw_microros.h>
#include <sensor_msgs/msg/compressed_image.h>
#include <esp_camera.h>
#include <ArduinoOTA.h>

// ===== 네트워크 설정 =====
char ssid[]     = "YOUR_WIFI_SSID";       // 공유기 이름 (2.4GHz)
char password[] = "YOUR_WIFI_PASSWORD";   // 공유기 비밀번호
char agent_ip[] = "192.168.0.188";   // WSL(=Windows PC) IP. 바뀌면 여기 수정
const uint16_t AGENT_PORT = 8888;

// ===== 카메라 설정 =====
const framesize_t FRAME_SIZE = FRAMESIZE_SVGA;  // 800x600. 측정 fps(q10, 라이브러리 재빌드 후 11/26): VGA 19 / SVGA 19 / XGA 12~14 / HD 7 / SXGA 7 / UXGA(최대) 4~5
const int JPEG_QUALITY = 10;                    // 0~63, 작을수록 선명+느림. (VGA 측정, 재빌드 전: q15 11 / q10 10.4 / q8 9.1 / q6 7.4 / q4 5.9 fps)

// AI Thinker ESP32-CAM 카메라 핀
#define PWDN_GPIO_NUM  32
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM   0
#define SIOD_GPIO_NUM  26
#define SIOC_GPIO_NUM  27
#define Y9_GPIO_NUM    35
#define Y8_GPIO_NUM    34
#define Y7_GPIO_NUM    39
#define Y6_GPIO_NUM    36
#define Y5_GPIO_NUM    21
#define Y4_GPIO_NUM    19
#define Y3_GPIO_NUM    18
#define Y2_GPIO_NUM     5
#define VSYNC_GPIO_NUM 25
#define HREF_GPIO_NUM  23
#define PCLK_GPIO_NUM  22

rcl_allocator_t allocator;
rclc_support_t support;
rcl_node_t node;
rcl_publisher_t img_pub;
sensor_msgs__msg__CompressedImage img_msg;

enum State { WAITING_AGENT, AGENT_AVAILABLE, AGENT_CONNECTED, AGENT_DISCONNECTED };
State state = WAITING_AGENT;

#define RCCHECK(fn) { if ((fn) != RCL_RET_OK) return false; }

bool camera_init() {
  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0;   // 카메라 클럭용 (LED는 7번 채널을 씀)
  c.ledc_timer   = LEDC_TIMER_0;
  c.pin_d0 = Y2_GPIO_NUM;  c.pin_d1 = Y3_GPIO_NUM;  c.pin_d2 = Y4_GPIO_NUM;  c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM;  c.pin_d5 = Y7_GPIO_NUM;  c.pin_d6 = Y8_GPIO_NUM;  c.pin_d7 = Y9_GPIO_NUM;
  c.pin_xclk = XCLK_GPIO_NUM;  c.pin_pclk = PCLK_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM; c.pin_href = HREF_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM; c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_pwdn = PWDN_GPIO_NUM;  c.pin_reset = RESET_GPIO_NUM;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_JPEG;     // 카메라 칩이 바로 JPEG로 압축해서 줌
  c.frame_size   = FRAME_SIZE;
  c.jpeg_quality = JPEG_QUALITY;
  c.fb_count     = 2;
  c.fb_location  = CAMERA_FB_IN_PSRAM;
  c.grab_mode    = CAMERA_GRAB_LATEST; // 항상 가장 최근 사진 (밀린 사진은 버림)
  if (esp_camera_init(&c) != ESP_OK) return false;

  // 차에 카메라가 거꾸로 달려 있어서 위아래 뒤집기 (원래 예제와 같은 설정)
  sensor_t *s = esp_camera_sensor_get();
  s->set_vflip(s, 1);    // 1 = 위아래 뒤집기
  s->set_hmirror(s, 0);  // 1 = 좌우 뒤집기 (거울)
  return true;
}

bool create_entities() {
  allocator = rcl_get_default_allocator();
  RCCHECK(rclc_support_init(&support, 0, NULL, &allocator));
  RCCHECK(rclc_node_init_default(&node, "camera_pub", "", &support));
  // reliable(기본) 이어야 큰 메시지를 조각내서 보낼 수 있음
  RCCHECK(rclc_publisher_init_default(&img_pub, &node,
          ROSIDL_GET_MSG_TYPE_SUPPORT(sensor_msgs, msg, CompressedImage), "rc_car/image/compressed"));
  return true;
}

void destroy_entities() {
  rmw_context_t *rmw_context = rcl_context_get_rmw_context(&support.context);
  (void)rmw_uros_set_context_entity_destroy_session_timeout(rmw_context, 0);
  rcl_publisher_fini(&img_pub, &node);
  rcl_node_fini(&node);
  rclc_support_fini(&support);
}

// 사진 한 장 찍어서 발행. 성공하면 true
bool publish_frame() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) return false;

  // 사진을 복사하지 않고, 메시지의 data 가 카메라 버퍼를 직접 가리키게 함
  img_msg.data.data     = fb->buf;
  img_msg.data.size     = fb->len;
  img_msg.data.capacity = fb->len;
  rcl_ret_t ret = rcl_publish(&img_pub, &img_msg, NULL);

  esp_camera_fb_return(fb);   // 다 보냈으면 버퍼 돌려주기
  return ret == RCL_RET_OK;
}

void setup() {
  Serial.begin(115200);

  if (!camera_init()) Serial.println("카메라 초기화 실패!");
  else                Serial.println("카메라 OK");

  // 메시지 고정 부분 (format, frame_id)
  static char fmt[] = "jpeg";
  static char frame_id[] = "rc_car_camera";
  img_msg.format.data = fmt;        img_msg.format.size = 4;  img_msg.format.capacity = sizeof(fmt);
  img_msg.header.frame_id.data = frame_id;
  img_msg.header.frame_id.size = strlen(frame_id);
  img_msg.header.frame_id.capacity = sizeof(frame_id);

  set_microros_wifi_transports(ssid, password, agent_ip, AGENT_PORT);
  WiFi.setSleep(false);   // Wi-Fi 절전 끄기 -> 전송이 조금 더 빨라짐
  Serial.print("WiFi OK, ESP32 IP: ");
  Serial.println(WiFi.localIP());

  ArduinoOTA.setHostname("esp32-cam-ros");
  ArduinoOTA.setPassword("YOUR_OTA_PASSWORD");
  ArduinoOTA.onStart([]() { esp_camera_deinit(); Serial.println("OTA 업로드 시작"); });
  ArduinoOTA.begin();
}

void loop() {
  ArduinoOTA.handle();

  switch (state) {
    case WAITING_AGENT:
      if (rmw_uros_ping_agent(100, 1) == RMW_RET_OK) state = AGENT_AVAILABLE;
      else delay(200);
      break;
    case AGENT_AVAILABLE:
      if (create_entities()) { state = AGENT_CONNECTED; Serial.println("Agent 연결됨!"); }
      else { destroy_entities(); state = WAITING_AGENT; }
      break;
    case AGENT_CONNECTED: {
      static unsigned long last_ping = 0, last_report = 0;
      static int frames = 0, fails = 0;
      static uint32_t bytes = 0;
      if (millis() - last_ping > 1000) {
        last_ping = millis();
        if (rmw_uros_ping_agent(100, 3) != RMW_RET_OK) { state = AGENT_DISCONNECTED; break; }
      }
      if (publish_frame()) frames++; else fails++;
      if (millis() - last_report > 2000) {   // 2초마다 시리얼로 속도 보고
        Serial.printf("[TX] %.1f fps, 실패 %d\n", frames * 1000.0 / (millis() - last_report), fails);
        last_report = millis(); frames = 0; fails = 0;
      }
      break;
    }
    case AGENT_DISCONNECTED:
      Serial.println("Agent 끊김 -> 재연결 대기");
      destroy_entities();
      state = WAITING_AGENT;
      break;
  }
}
