#include <Arduino.h>   // .cpp 에서는 직접 넣어야 함 (.ino 는 자동으로 넣어줌)
// led_sub (ESP32): /rc_car/led 를 ESP32가 직접 구독해서 플래시 LED(GPIO 4) 밝기 조절 (ESP32-CAM)
//   받은 값 0     : LED 끔
//   받은 값 1~10  : 밝기 단계 (PWM = 값 x 25.5, 10 -> 255 최대)
//
// 보드: AI Thinker ESP32-CAM / ESP32 코어 2.0.17 / 파티션 Minimal SPIFFS (OTA용)
// 라이브러리: micro_ros_arduino (v2.0.8-jazzy)
// OTA: 호스트명 esp32-cam-ros -> ~/microros_ws/ota/ota_upload.sh 로 무선 업로드

#include <micro_ros_arduino.h>
#include <rcl/rcl.h>
#include <rclc/rclc.h>
#include <rclc/executor.h>
#include <rmw_microros/rmw_microros.h>
#include <std_msgs/msg/int32.h>
#include <ArduinoOTA.h>

// ===== 네트워크 설정 =====
char ssid[]     = "YOUR_WIFI_SSID";       // 공유기 이름 (2.4GHz)
char password[] = "YOUR_WIFI_PASSWORD";   // 공유기 비밀번호
char agent_ip[] = "192.168.0.188";   // WSL(=Windows PC) IP. 바뀌면 여기 수정
const uint16_t AGENT_PORT = 8888;

// ===== LED 핀 =====
#define LED_GPIO_NUM 4                // ESP32-CAM 플래시 LED (매우 밝음!)
const float BRIGHT_SCALE = 25.5;      // 받은 값 1 당 PWM 25.5 (10단계 = 255)
// PWM 설정: analogWrite 기본값(약 1kHz)은 귀에 들리는 소리라 LED 회로에서 삐 소리가 남
//           -> 20kHz(귀에 안 들림)로 직접 설정
const int LED_PWM_CH   = 7;           // LEDC 채널 (0번은 나중에 카메라가 쓰므로 피함)
const int LED_PWM_FREQ = 20000;       // 20kHz
const int LED_PWM_BITS = 8;           // 0~255

rcl_allocator_t allocator;
rclc_support_t support;
rcl_node_t node;
rcl_subscription_t led_sub;
rclc_executor_t executor;
std_msgs__msg__Int32 led_msg;

enum State { WAITING_AGENT, AGENT_AVAILABLE, AGENT_CONNECTED, AGENT_DISCONNECTED };
State state = WAITING_AGENT;

#define RCCHECK(fn) { if ((fn) != RCL_RET_OK) return false; }

// LED 밝기 쓰기 (0~255)
void led_set(int pwm) {
  ledcWrite(LED_PWM_CH, pwm);
}

// /rc_car/led 를 받으면 실행
void led_callback(const void *msgin) {
  const std_msgs__msg__Int32 *m = (const std_msgs__msg__Int32 *)msgin;
  int level = m->data;
  if (level < 0)  level = 0;
  if (level > 10) level = 10;
  int pwm = (int)(level * BRIGHT_SCALE);
  led_set(pwm);
  Serial.printf("[RX] /rc_car/led = %d -> PWM %d\n", level, pwm);
}

bool create_entities() {
  allocator = rcl_get_default_allocator();
  RCCHECK(rclc_support_init(&support, 0, NULL, &allocator));
  RCCHECK(rclc_node_init_default(&node, "led_sub", "", &support));
  RCCHECK(rclc_subscription_init_default(&led_sub, &node,
          ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Int32), "rc_car/led"));
  executor = rclc_executor_get_zero_initialized_executor();
  RCCHECK(rclc_executor_init(&executor, &support.context, 1, &allocator));
  RCCHECK(rclc_executor_add_subscription(&executor, &led_sub, &led_msg, &led_callback, ON_NEW_DATA));
  return true;
}

void destroy_entities() {
  rmw_context_t *rmw_context = rcl_context_get_rmw_context(&support.context);
  (void)rmw_uros_set_context_entity_destroy_session_timeout(rmw_context, 0);
  rcl_subscription_fini(&led_sub, &node);
  rclc_executor_fini(&executor);
  rcl_node_fini(&node);
  rclc_support_fini(&support);
}

void setup() {
  Serial.begin(115200);
  ledcSetup(LED_PWM_CH, LED_PWM_FREQ, LED_PWM_BITS);
  ledcAttachPin(LED_GPIO_NUM, LED_PWM_CH);
  led_set(0);

  set_microros_wifi_transports(ssid, password, agent_ip, AGENT_PORT);
  Serial.print("WiFi OK, ESP32 IP: ");
  Serial.println(WiFi.localIP());

  ArduinoOTA.setHostname("esp32-cam-ros");
  ArduinoOTA.setPassword("YOUR_OTA_PASSWORD");
  ArduinoOTA.onStart([]() { led_set(0); Serial.println("OTA 업로드 시작"); });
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
      static unsigned long last_ping = 0;
      if (millis() - last_ping > 1000) {
        last_ping = millis();
        if (rmw_uros_ping_agent(100, 3) != RMW_RET_OK) { state = AGENT_DISCONNECTED; break; }
      }
      rclc_executor_spin_some(&executor, RCL_MS_TO_NS(10));
      break;
    }
    case AGENT_DISCONNECTED:
      Serial.println("Agent 끊김 -> LED 끄고 재연결 대기");
      led_set(0);
      destroy_entities();
      state = WAITING_AGENT;
      break;
  }
}
