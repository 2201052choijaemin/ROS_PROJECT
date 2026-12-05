#include <Arduino.h>   // .cpp 에서는 직접 넣어야 함 (.ino 는 자동으로 넣어줌)
// rc_car_sub (ESP32): 모터 + LED + 카메라를 합친 RC카 펌웨어 (ESP32-CAM, micro-ROS 노드 1개)
//   [구독] /rc_car/cmd_vel  (geometry_msgs/Twist) -> 모터 (motor_sub 과 같음)
//   [구독] /rc_car/led      (std_msgs/Int32)      -> 플래시 LED 밝기 (led_sub 과 같음)
//   [발행] /rc_car/image/compressed (sensor_msgs/CompressedImage) -> 카메라 사진 10Hz (camera_pub 과 같음)
//
// 노드 1개 안에 구독 2개 + 발행 1개 + 타이머 1개.
// executor(실행기) 하나가 "모터 명령 도착 / LED 명령 도착 / 사진 보낼 시간" 3가지를 차례로 처리함.
//
// 보드: AI Thinker ESP32-CAM / ESP32 코어 2.0.17 / 파티션 Minimal SPIFFS (OTA용)
// 라이브러리: micro_ros_arduino (v2.0.8-jazzy, MTU 1400 / 출력 history 16 / heartbeat 10ms 로 다시 빌드)
// OTA: 호스트명 esp32-cam-ros -> ~/microros_ws/ota/ota_upload.sh ~/ros2_ws/src/rc_car/src/rc_car_sub.cpp

#include <micro_ros_arduino.h>
#include <rcl/rcl.h>
#include <rclc/rclc.h>
#include <rclc/executor.h>
#include <rmw_microros/rmw_microros.h>
#include <geometry_msgs/msg/twist.h>
#include <std_msgs/msg/int32.h>
#include <sensor_msgs/msg/compressed_image.h>
#include <esp_camera.h>
#include <ArduinoOTA.h>

// ===== 네트워크 설정 =====
char ssid[]     = "YOUR_WIFI_NAME";   // 공유기 이름 (2.4GHz)
char password[] = "YOUR_WIFI_PASSWORD";
char agent_ip[] = "192.168.0.188";   // Agent를 실행하는 PC의 IP (ipconfig로 확인해서 바꾸기)
const uint16_t AGENT_PORT = 8888;

// ===== 모터 설정 (Keyestudio 원본과 같은 핀) =====
#define MOTOR_R_PIN_1 14
#define MOTOR_R_PIN_2 15
#define MOTOR_L_PIN_1 13
#define MOTOR_L_PIN_2 12
const float SPEED_SCALE = 25.5;          // 받은 값 1 당 PWM 25.5 (10단계 = 255)
const float RIGHT_GAIN = 0.93;           // 오른쪽 모터 힘 보정 (오른쪽이 더 셈 -> 3단계(기본 속도)에서 똑바로 가도록 맞춘 값)
const unsigned long MOVE_TIME_MS = 2000; // 명령 1번에 움직이는 시간 (지나면 자동 정지)
int motor_speed = 76;                    // 현재 속도 0~255 (처음 3단계)
unsigned long stop_at = 0;               // 이 시간이 되면 자동 정지 (0 = 정지 상태)

// ===== LED 설정 =====
#define LED_GPIO_NUM 4                   // ESP32-CAM 플래시 LED
const float BRIGHT_SCALE = 25.5;         // 받은 값 1 당 PWM 25.5 (10단계 = 255)
const int LED_PWM_CH   = 7;              // LEDC 채널 7 (카메라 0번, 모터 12~15번과 겹치지 않음)
const int LED_PWM_FREQ = 20000;          // 20kHz (1kHz는 삐 소리가 남)
const int LED_PWM_BITS = 8;              // 0~255

// ===== 카메라 설정 =====
const framesize_t FRAME_SIZE = FRAMESIZE_SVGA;  // 800x600
const int JPEG_QUALITY = 10;                    // 0~63, 작을수록 선명하지만 사진이 커짐
const int PUBLISH_HZ = 10;                      // 1초에 보낼 사진 수 (타이머로 고정)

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

// ===== micro-ROS 객체 =====
rcl_allocator_t allocator;
rclc_support_t support;
rcl_node_t node;
rcl_subscription_t cmd_sub;              // 모터 명령 구독
rcl_subscription_t led_sub;              // LED 명령 구독
rcl_publisher_t img_pub;                 // 카메라 사진 발행
rcl_timer_t timer;                       // PUBLISH_HZ 주기로 사진을 보내게 하는 타이머
rclc_executor_t executor;                // 구독 2개 + 타이머 1개를 처리하는 실행기
geometry_msgs__msg__Twist cmd_msg;
std_msgs__msg__Int32 led_msg;
sensor_msgs__msg__CompressedImage img_msg;

enum State { WAITING_AGENT, AGENT_AVAILABLE, AGENT_CONNECTED, AGENT_DISCONNECTED };
State state = WAITING_AGENT;

#define RCCHECK(fn) { if ((fn) != RCL_RET_OK) return false; }

// ================= 모터 =================
// 모터 4개 핀에 PWM 값 쓰기 (R1, R2, L1, L2)
void motor(int r1, int r2, int l1, int l2) {
  analogWrite(MOTOR_R_PIN_1, r1 * RIGHT_GAIN);   // 오른쪽만 보정
  analogWrite(MOTOR_R_PIN_2, r2 * RIGHT_GAIN);
  analogWrite(MOTOR_L_PIN_1, l1);
  analogWrite(MOTOR_L_PIN_2, l2);
}
void car_forward()  { motor(0, motor_speed, motor_speed, 0); }
void car_backward() { motor(motor_speed, 0, 0, motor_speed); }
void car_left()     { motor(0, motor_speed, 0, motor_speed); }
void car_right()    { motor(motor_speed, 0, motor_speed, 0); }
void car_stop()     { motor(0, 0, 0, 0); stop_at = 0; }

// 받은 값 크기 -> PWM 속도 (0~255)
int to_speed(float v) {
  int sp = (int)(fabs(v) * SPEED_SCALE);
  if (sp > 255) sp = 255;
  return sp;
}

// /rc_car/cmd_vel 을 받으면 실행
void cmd_callback(const void *msgin) {
  const geometry_msgs__msg__Twist *m = (const geometry_msgs__msg__Twist *)msgin;
  const char *action;
  float v = (m->linear.x != 0) ? m->linear.x : m->angular.z;
  motor_speed = to_speed(v);
  if      (m->linear.x  > 0) { car_forward();  action = "forward"; }
  else if (m->linear.x  < 0) { car_backward(); action = "backward"; }
  else if (m->angular.z > 0) { car_left();     action = "left"; }
  else if (m->angular.z < 0) { car_right();    action = "right"; }
  else                       { car_stop();     action = "stop"; }

  if (strcmp(action, "stop") != 0) stop_at = millis() + MOVE_TIME_MS;
  Serial.printf("[모터] linear.x=%.2f angular.z=%.2f -> %s (speed %d)\n", m->linear.x, m->angular.z, action, motor_speed);
}

// ================= LED =================
void led_set(int pwm) { ledcWrite(LED_PWM_CH, pwm); }

// /rc_car/led 를 받으면 실행
void led_callback(const void *msgin) {
  const std_msgs__msg__Int32 *m = (const std_msgs__msg__Int32 *)msgin;
  int level = m->data;
  if (level < 0)  level = 0;
  if (level > 10) level = 10;
  int pwm = (int)(level * BRIGHT_SCALE);
  led_set(pwm);
  Serial.printf("[LED] %d단계 -> PWM %d\n", level, pwm);
}

// ================= 카메라 =================
bool camera_init() {
  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0;   // 카메라 클럭용 (LED 7번, 모터 12~15번과 겹치지 않음)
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
  s->set_vflip(s, 1);
  s->set_hmirror(s, 0);
  return true;
}

// 사진 한 장 찍어서 발행. 성공하면 true
bool publish_frame() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) return false;

  // 찍은 시각 기록 (PC와 맞춘 시계 기준)
  int64_t ns = rmw_uros_epoch_nanos();
  img_msg.header.stamp.sec     = (int32_t)(ns / 1000000000LL);
  img_msg.header.stamp.nanosec = (uint32_t)(ns % 1000000000LL);

  // 사진을 복사하지 않고, 메시지의 data 가 카메라 버퍼를 직접 가리키게 함
  img_msg.data.data     = fb->buf;
  img_msg.data.size     = fb->len;
  img_msg.data.capacity = fb->len;
  rcl_ret_t ret = rcl_publish(&img_pub, &img_msg, NULL);

  esp_camera_fb_return(fb);   // 다 보냈으면 버퍼 돌려주기
  return ret == RCL_RET_OK;
}

// 타이머 콜백: PUBLISH_HZ 주기마다 한 번 실행 -> 사진 1장 발행
int tx_frames = 0, tx_fails = 0;   // 시리얼 보고용 카운트
void timer_callback(rcl_timer_t *t, int64_t last_call_time) {
  (void)last_call_time;
  if (t == NULL) return;
  if (publish_frame()) tx_frames++; else tx_fails++;
}

// ================= micro-ROS 연결 =================
bool create_entities() {
  allocator = rcl_get_default_allocator();
  RCCHECK(rclc_support_init(&support, 0, NULL, &allocator));
  RCCHECK(rclc_node_init_default(&node, "rc_car_sub", "", &support));

  // 구독 2개 (모터, LED)
  RCCHECK(rclc_subscription_init_default(&cmd_sub, &node,
          ROSIDL_GET_MSG_TYPE_SUPPORT(geometry_msgs, msg, Twist), "rc_car/cmd_vel"));
  RCCHECK(rclc_subscription_init_default(&led_sub, &node,
          ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Int32), "rc_car/led"));
  // 발행 1개 (카메라). reliable(기본) 이어야 큰 메시지를 조각내서 보낼 수 있음
  RCCHECK(rclc_publisher_init_default(&img_pub, &node,
          ROSIDL_GET_MSG_TYPE_SUPPORT(sensor_msgs, msg, CompressedImage), "rc_car/image/compressed"));

  // Agent(PC)와 시계 맞추기 -> header.stamp 에 PC와 같은 기준의 시각을 넣을 수 있음
  rmw_uros_sync_session(1000);
  // 1000 / PUBLISH_HZ ms 마다 timer_callback 실행 (10Hz -> 100ms)
  RCCHECK(rclc_timer_init_default(&timer, &support, RCL_MS_TO_NS(1000 / PUBLISH_HZ), timer_callback));

  // 실행기에 3가지 등록: 모터 구독, LED 구독, 카메라 타이머
  executor = rclc_executor_get_zero_initialized_executor();
  RCCHECK(rclc_executor_init(&executor, &support.context, 3, &allocator));
  RCCHECK(rclc_executor_add_subscription(&executor, &cmd_sub, &cmd_msg, &cmd_callback, ON_NEW_DATA));
  RCCHECK(rclc_executor_add_subscription(&executor, &led_sub, &led_msg, &led_callback, ON_NEW_DATA));
  RCCHECK(rclc_executor_add_timer(&executor, &timer));
  return true;
}

void destroy_entities() {
  rmw_context_t *rmw_context = rcl_context_get_rmw_context(&support.context);
  (void)rmw_uros_set_context_entity_destroy_session_timeout(rmw_context, 0);
  rclc_executor_fini(&executor);
  rcl_timer_fini(&timer);
  rcl_subscription_fini(&cmd_sub, &node);
  rcl_subscription_fini(&led_sub, &node);
  rcl_publisher_fini(&img_pub, &node);
  rcl_node_fini(&node);
  rclc_support_fini(&support);
}

// 연결이 끊기거나 OTA 업로드할 때: 차 멈추고 LED 끄기
void safe_off() {
  car_stop();
  led_set(0);
}

void setup() {
  Serial.begin(115200);

  // 모터 핀
  pinMode(MOTOR_R_PIN_1, OUTPUT);
  pinMode(MOTOR_R_PIN_2, OUTPUT);
  pinMode(MOTOR_L_PIN_1, OUTPUT);
  pinMode(MOTOR_L_PIN_2, OUTPUT);
  car_stop();

  // LED (20kHz PWM)
  ledcSetup(LED_PWM_CH, LED_PWM_FREQ, LED_PWM_BITS);
  ledcAttachPin(LED_GPIO_NUM, LED_PWM_CH);
  led_set(0);

  // 카메라
  if (!camera_init()) Serial.println("카메라 초기화 실패!");
  else                Serial.println("카메라 OK");

  // 사진 메시지 고정 부분 (format, frame_id)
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
  ArduinoOTA.onStart([]() { safe_off(); esp_camera_deinit(); Serial.println("OTA 업로드 시작"); });
  ArduinoOTA.begin();
}

void loop() {
  ArduinoOTA.handle();

  // 모터: 2초 지나면 자동 정지
  if (stop_at != 0 && (long)(millis() - stop_at) >= 0) {
    car_stop();
    Serial.println("[모터] 자동 정지");
  }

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
      static int ping_fail = 0;
      // 도착한 명령(모터/LED)이나 시간이 된 타이머(카메라)가 있으면 실행 (최대 10ms 기다림)
      rclc_executor_spin_some(&executor, RCL_MS_TO_NS(10));
      // 1초마다 Agent 연결 확인. 한 번에 50ms만 기다리고, 3번 연속 실패해야 끊김으로 판단
      if (millis() - last_ping > 1000) {
        last_ping = millis();
        if (rmw_uros_ping_agent(50, 1) == RMW_RET_OK) ping_fail = 0;
        else if (++ping_fail >= 3) { ping_fail = 0; state = AGENT_DISCONNECTED; break; }
      }
      if (millis() - last_report > 2000) {   // 2초마다 시리얼로 사진 전송 속도 보고
        Serial.printf("[카메라] %.1f fps, 실패 %d\n", tx_frames * 1000.0 / (millis() - last_report), tx_fails);
        last_report = millis(); tx_frames = 0; tx_fails = 0;
      }
      break;
    }
    case AGENT_DISCONNECTED:
      Serial.println("Agent 끊김 -> 정지, LED 끄고 재연결 대기");
      safe_off();
      destroy_entities();
      state = WAITING_AGENT;
      break;
  }
}
