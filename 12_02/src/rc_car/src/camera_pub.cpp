#include <Arduino.h>   // Arduino 기본 함수 사용 (.cpp에서는 직접 선언)
// camera_pub (ESP32): 카메라 사진(JPEG)을 ESP32가 직접 ROS 토픽으로 발행 (ESP32-CAM)
//   토픽: /rc_car/image/compressed (sensor_msgs/CompressedImage, format = "jpeg")
//   HTTP/웹서버 없음 -> 영상도 micro-ROS(Agent)를 통해서만 나감
//   사진 한 장(수십 KB)은 micro-ROS가 1400바이트 단위의 전송 조각으로 나누고, Agent가 다시 합쳐줌
//   (micro_ros_arduino를 MTU 1400 / 출력 history 16으로 다시 빌드한 라이브러리 필요. 원래는 512 / 4)
//
// 보드: AI Thinker ESP32-CAM / ESP32 코어 2.0.17 / 파티션 Minimal SPIFFS (OTA용)
// 라이브러리: micro_ros_arduino (v2.0.8-jazzy)
// OTA: 호스트명 esp32-cam-ros -> ~/microros_ws/ota/ota_upload.sh로 무선 업로드

#include <micro_ros_arduino.h>          // ESP32에서 micro-ROS 통신 기능 사용
#include <rcl/rcl.h>                    // ROS2 기본 통신 및 노드 관리 기능
#include <rclc/rclc.h>                  // 임베디드 환경에서 ROS2 노드 및 발행자 생성
#include <rmw_microros/rmw_microros.h>  // micro-ROS Agent 연결 상태 확인 및 관리
#include <sensor_msgs/msg/compressed_image.h> // 압축된 이미지 메시지 사용
#include <esp_camera.h>                 // ESP32-CAM 카메라 제어 및 이미지 촬영 기능
#include <ArduinoOTA.h>                 // WiFi를 이용한 무선 코드 업로드 기능

// ===== 네트워크 설정 =====
char ssid[]     = "YOUR_WIFI_SSID";       // 연결할 WiFi 이름 (2.4GHz)
char password[] = "YOUR_WIFI_PASSWORD";   // 연결할 WiFi 비밀번호
char agent_ip[] = "192.168.0.188";        // micro-ROS Agent가 실행되는 PC의 접속 IP
const uint16_t AGENT_PORT = 8888;         // micro-ROS Agent의 UDP 통신 포트

// ===== 카메라 설정 =====
const framesize_t FRAME_SIZE = FRAMESIZE_SVGA; // 카메라 해상도 설정 (800x600, 측정값 약 16fps)
const int JPEG_QUALITY = 10;                   // JPEG 압축 품질 설정 (0~63, 작을수록 고화질 및 데이터 크기 증가)

// AI Thinker ESP32-CAM 카메라 핀
#define PWDN_GPIO_NUM  32  // 카메라 전원 절전 모드 제어 핀
#define RESET_GPIO_NUM -1  // 카메라 리셋 핀 (-1은 별도 GPIO 사용 안 함)
#define XCLK_GPIO_NUM   0  // 카메라에 공급하는 외부 클럭 신호 핀
#define SIOD_GPIO_NUM  26  // SCCB 통신 데이터 핀 (카메라 설정값 전달)
#define SIOC_GPIO_NUM  27  // SCCB 통신 클럭 핀
#define Y9_GPIO_NUM    35  // 카메라 이미지 데이터 D7 핀
#define Y8_GPIO_NUM    34  // 카메라 이미지 데이터 D6 핀
#define Y7_GPIO_NUM    39  // 카메라 이미지 데이터 D5 핀
#define Y6_GPIO_NUM    36  // 카메라 이미지 데이터 D4 핀
#define Y5_GPIO_NUM    21  // 카메라 이미지 데이터 D3 핀
#define Y4_GPIO_NUM    19  // 카메라 이미지 데이터 D2 핀
#define Y3_GPIO_NUM    18  // 카메라 이미지 데이터 D1 핀
#define Y2_GPIO_NUM     5  // 카메라 이미지 데이터 D0 핀
#define VSYNC_GPIO_NUM 25  // 이미지 프레임의 수직 동기화 신호 핀
#define HREF_GPIO_NUM  23  // 이미지의 유효한 수평 데이터 구간을 나타내는 핀
#define PCLK_GPIO_NUM  22  // 이미지 픽셀 데이터의 전송 타이밍을 결정하는 클럭 핀

rcl_allocator_t allocator;                 // ROS2 객체 생성에 필요한 메모리 할당 관리자
rclc_support_t support;                    // micro-ROS 통신 환경 및 컨텍스트 관리
rcl_node_t node;                           // ROS2 노드 객체
rcl_publisher_t img_pub;                   // 압축 이미지 메시지를 발행하는 Publisher 객체
sensor_msgs__msg__CompressedImage img_msg; // JPEG 이미지 및 관련 정보를 저장하는 메시지 객체

enum State { WAITING_AGENT, AGENT_AVAILABLE, AGENT_CONNECTED, AGENT_DISCONNECTED }; // Agent 연결 상태 정의
State state = WAITING_AGENT;               // 초기 상태를 Agent 연결 대기 상태로 설정

#define RCCHECK(fn) { if ((fn) != RCL_RET_OK) return false; } // ROS2 함수 실행 실패 시 false 반환

bool camera_init() {                       // ESP32-CAM 카메라를 초기화하는 함수
  camera_config_t c = {};                  // 카메라 설정 구조체 생성 및 모든 값 초기화
  c.ledc_channel = LEDC_CHANNEL_0;         // 카메라 외부 클럭 생성에 사용할 LEDC 채널 0 설정
  c.ledc_timer   = LEDC_TIMER_0;           // 카메라 외부 클럭 생성에 사용할 LEDC 타이머 0 설정
  c.pin_d0 = Y2_GPIO_NUM;  c.pin_d1 = Y3_GPIO_NUM;  c.pin_d2 = Y4_GPIO_NUM;  c.pin_d3 = Y5_GPIO_NUM; // 이미지 데이터 하위 4비트 핀 설정
  c.pin_d4 = Y6_GPIO_NUM;  c.pin_d5 = Y7_GPIO_NUM;  c.pin_d6 = Y8_GPIO_NUM;  c.pin_d7 = Y9_GPIO_NUM; // 이미지 데이터 상위 4비트 핀 설정
  c.pin_xclk = XCLK_GPIO_NUM;  c.pin_pclk = PCLK_GPIO_NUM; // 외부 클럭 및 픽셀 클럭 핀 설정
  c.pin_vsync = VSYNC_GPIO_NUM; c.pin_href = HREF_GPIO_NUM; // 수직 동기화 및 수평 데이터 구간 신호 핀 설정
  c.pin_sccb_sda = SIOD_GPIO_NUM; c.pin_sccb_scl = SIOC_GPIO_NUM; // 카메라 설정을 위한 SCCB 데이터 및 클럭 핀 설정
  c.pin_pwdn = PWDN_GPIO_NUM;  c.pin_reset = RESET_GPIO_NUM; // 카메라 전원 제어 및 리셋 핀 설정
  c.xclk_freq_hz = 20000000;               // 카메라 외부 클럭 주파수를 20MHz로 설정
  c.pixel_format = PIXFORMAT_JPEG;         // 카메라에서 촬영한 이미지를 JPEG 형식으로 압축하여 출력
  c.frame_size   = FRAME_SIZE;             // 앞에서 지정한 카메라 해상도(800x600) 적용
  c.jpeg_quality = JPEG_QUALITY;           // 앞에서 지정한 JPEG 압축 품질 적용
  c.fb_count     = 2;                      // 이미지 프레임 버퍼를 2개 사용하여 연속 촬영 성능 향상
  c.fb_location  = CAMERA_FB_IN_PSRAM;     // 이미지 프레임 버퍼를 외부 확장 메모리(PSRAM)에 저장
  c.grab_mode    = CAMERA_GRAB_LATEST;     // 오래된 프레임 대신 최신 프레임을 우선적으로 가져오도록 설정
  if (esp_camera_init(&c) != ESP_OK) return false; // 카메라 초기화 실행 및 실패 시 false 반환

  // 차에 카메라가 거꾸로 달려 있어서 위아래 뒤집기 (원래 예제와 같은 설정)
  sensor_t *s = esp_camera_sensor_get();   // 카메라 센서 설정을 제어할 수 있는 포인터 가져오기
  s->set_vflip(s, 1);                      // 이미지 상하 반전 활성화 (거꾸로 장착된 카메라 보정)
  s->set_hmirror(s, 0);                    // 이미지 좌우 반전 비활성화 (1이면 거울 모드)
  return true;                            // 카메라 초기화 및 설정 성공
}

bool create_entities() {                  // ROS2 이미지 발행에 필요한 통신 객체를 생성하는 함수
  allocator = rcl_get_default_allocator(); // 기본 메모리 할당 관리자 가져오기
  RCCHECK(rclc_support_init(&support, 0, NULL, &allocator)); // micro-ROS 통신 환경 초기화
  RCCHECK(rclc_node_init_default(&node, "camera_pub", "", &support)); // camera_pub 이름의 ROS2 노드 생성
  // reliable(기본)이어야 micro-ROS에서 큰 메시지를 조각내서 보낼 수 있음
  RCCHECK(rclc_publisher_init_default(&img_pub, &node, // 기본 QoS를 사용하는 이미지 Publisher 생성
          ROSIDL_GET_MSG_TYPE_SUPPORT(sensor_msgs, msg, CompressedImage), "rc_car/image/compressed")); // CompressedImage 형식의 이미지 발행 토픽 설정
  return true;                            // 모든 ROS2 통신 객체 생성 성공
}

void destroy_entities() {                 // 생성된 ROS2 통신 객체들을 해제하는 함수
  rmw_context_t *rmw_context = rcl_context_get_rmw_context(&support.context); // 현재 micro-ROS 통신 컨텍스트 가져오기
  (void)rmw_uros_set_context_entity_destroy_session_timeout(rmw_context, 0); // Agent 응답을 기다리지 않고 통신 객체를 해제하도록 설정
  rcl_publisher_fini(&img_pub, &node);      // 이미지 Publisher 객체 해제
  rcl_node_fini(&node);                    // ROS2 노드 객체 해제
  rclc_support_fini(&support);             // micro-ROS 통신 환경 및 관련 자원 해제
}

// 사진 한 장 찍어서 발행. 성공하면 true
bool publish_frame() {                    // 카메라에서 이미지 한 장을 가져와 ROS2 토픽으로 발행하는 함수
  camera_fb_t *fb = esp_camera_fb_get();    // 카메라에서 촬영된 이미지 프레임 버퍼 가져오기
  if (!fb) return false;                   // 이미지 프레임을 가져오지 못하면 false 반환

  // 사진을 복사하지 않고, 메시지의 data가 카메라 버퍼를 직접 가리키게 함
  img_msg.data.data     = fb->buf;         // 이미지 메시지의 데이터 포인터를 카메라 JPEG 버퍼에 직접 연결
  img_msg.data.size     = fb->len;         // 실제 JPEG 이미지 데이터의 크기 설정 (바이트 단위)
  img_msg.data.capacity = fb->len;         // 이미지 데이터 배열의 사용 가능한 용량 설정
  rcl_ret_t ret = rcl_publish(&img_pub, &img_msg, NULL); // JPEG 이미지 메시지를 ROS2 토픽으로 발행하고 결과 저장

  esp_camera_fb_return(fb);                // 발행 함수 실행이 끝난 이미지 버퍼를 카메라에 반환하여 재사용
  return ret == RCL_RET_OK;                // 이미지 발행에 성공하면 true, 실패하면 false 반환
}

void setup() {                            // ESP32 전원이 켜지거나 재시작할 때 한 번 실행
  Serial.begin(115200);                    // 시리얼 통신 속도를 115200bps로 설정

  if (!camera_init()) Serial.println("카메라 초기화 실패!"); // 카메라 초기화 실패 시 오류 메시지 출력
  else                Serial.println("카메라 OK");         // 카메라 초기화 성공 시 정상 메시지 출력

  // 메시지 고정 부분 (format, frame_id)
  static char fmt[] = "jpeg";              // 압축 이미지의 데이터 형식을 JPEG로 지정
  static char frame_id[] = "rc_car_camera"; // 이미지가 속하는 카메라 좌표계 식별 이름 설정
  img_msg.format.data = fmt;        img_msg.format.size = 4;  img_msg.format.capacity = sizeof(fmt); // 이미지 형식 문자열의 주소, 길이, 전체 메모리 크기 설정
  img_msg.header.frame_id.data = frame_id; // 메시지 헤더에 카메라 좌표계 이름 연결
  img_msg.header.frame_id.size = strlen(frame_id); // 카메라 좌표계 이름의 문자열 길이 설정 (NULL 문자 제외)
  img_msg.header.frame_id.capacity = sizeof(frame_id); // 카메라 좌표계 이름의 전체 배열 크기 설정 (NULL 문자 포함)

  set_microros_wifi_transports(ssid, password, agent_ip, AGENT_PORT); // WiFi 연결 및 micro-ROS Agent 통신 환경 설정
  WiFi.setSleep(false);                    // WiFi 절전 기능을 비활성화하여 이미지 전송 지연 감소
  Serial.print("WiFi OK, ESP32 IP: ");     // WiFi 연결 완료 메시지 출력
  Serial.println(WiFi.localIP());         // ESP32에 할당된 IP 주소 출력

  ArduinoOTA.setHostname("esp32-cam-ros"); // 무선 업로드 시 사용할 ESP32 호스트 이름 설정
  ArduinoOTA.setPassword("YOUR_OTA_PASSWORD"); // 무선 코드 업로드 시 사용할 인증 비밀번호 설정
  ArduinoOTA.onStart([]() { esp_camera_deinit(); Serial.println("OTA 업로드 시작"); }); // 무선 업로드 시작 시 카메라 동작 종료 및 메시지 출력
  ArduinoOTA.begin();                     // OTA 무선 코드 업로드 기능 활성화
}

void loop() {                             // setup() 실행 이후 반복적으로 실행되는 함수
  ArduinoOTA.handle();                    // 무선 코드 업로드 요청이 있는지 확인하고 처리

  switch (state) {                        // 현재 micro-ROS Agent 연결 상태에 따라 동작
    case WAITING_AGENT:                   // Agent 연결을 기다리는 상태
      if (rmw_uros_ping_agent(100, 1) == RMW_RET_OK) state = AGENT_AVAILABLE; // 100ms 제한 시간으로 Agent 응답을 1회 확인하고 성공하면 상태 변경
      else delay(200);                    // Agent 응답이 없으면 200ms 대기 후 다시 확인
      break;                              // 현재 상태의 처리 종료
    case AGENT_AVAILABLE:                // Agent와 통신 가능한 상태
      if (create_entities()) { state = AGENT_CONNECTED; Serial.println("Agent 연결됨!"); } // ROS2 객체 생성 성공 시 연결 완료 상태로 변경
      else { destroy_entities(); state = WAITING_AGENT; } // 객체 생성 실패 시 자원 해제 후 연결 대기 상태로 변경
      break;                              // 현재 상태의 처리 종료
    case AGENT_CONNECTED: {              // Agent 연결이 완료되어 이미지를 발행하는 상태
      static unsigned long last_ping = 0, last_report = 0; // 마지막 Agent 연결 확인 시각 및 FPS 출력 시각 저장
      static int frames = 0, fails = 0;  // 이미지 발행 성공 횟수 및 실패 횟수 저장
      static uint32_t bytes = 0;         // 이미지 전송량 저장을 위한 변수 (현재 코드에서는 사용하지 않음)
      if (millis() - last_ping > 1000) { // 마지막 Agent 연결 확인 후 1초가 지났는지 확인
        last_ping = millis();            // 현재 시각을 마지막 연결 확인 시각으로 갱신
        if (rmw_uros_ping_agent(100, 3) != RMW_RET_OK) { state = AGENT_DISCONNECTED; break; } // Agent 응답 확인 실패 시 연결 끊김 상태로 변경
      }
      if (publish_frame()) frames++; else fails++; // 이미지 발행 성공 시 성공 횟수 증가, 실패 시 실패 횟수 증가
      if (millis() - last_report > 2000) { // 마지막 FPS 출력 이후 2초가 지났는지 확인
        Serial.printf("[TX] %.1f fps, 실패 %d\n", frames * 1000.0 / (millis() - last_report), fails); // 초당 이미지 발행 성공 횟수(FPS) 및 실패 횟수 출력
        last_report = millis(); frames = 0; fails = 0; // 현재 시각으로 출력 기준 갱신 및 성공·실패 횟수 초기화
      }
      break;                              // 현재 상태의 처리 종료
    }
    case AGENT_DISCONNECTED:             // Agent와 연결이 끊어진 상태
      Serial.println("Agent 끊김 -> 재연결 대기"); // 연결 끊김 및 재연결 대기 메시지 출력
      destroy_entities();                // 기존 ROS2 통신 객체 및 사용 자원 해제
      state = WAITING_AGENT;             // Agent 재연결을 위해 연결 대기 상태로 변경
      break;                             // 현재 상태의 처리 종료
  }
}
