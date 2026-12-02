#include <Arduino.h>   // Arduino 기본 함수 사용 (.cpp에서는 직접 선언)
// led_sub (ESP32): /rc_car/led를 ESP32가 직접 구독해서 플래시 LED(GPIO 4) 밝기 조절 (ESP32-CAM)
//   받은 값 0     : LED 끔
//   받은 값 1~10  : 밝기 단계 (PWM = 값 x 25.5, 10 -> 255 최대)
//
// 보드: AI Thinker ESP32-CAM / ESP32 코어 2.0.17 / 파티션 Minimal SPIFFS (OTA용)
// 라이브러리: micro_ros_arduino (v2.0.8-jazzy)
// OTA: 호스트명 esp32-cam-ros -> ~/microros_ws/ota/ota_upload.sh로 무선 업로드

#include <micro_ros_arduino.h>          // ESP32에서 micro-ROS 통신 기능 사용
#include <rcl/rcl.h>                    // ROS2 기본 통신 및 노드 관리 기능
#include <rclc/rclc.h>                  // 임베디드 환경에서 ROS2 노드 및 구독자 생성
#include <rclc/executor.h>              // 수신된 ROS2 메시지 및 콜백 함수 처리
#include <rmw_microros/rmw_microros.h>  // micro-ROS Agent 연결 상태 확인 및 관리
#include <std_msgs/msg/int32.h>         // 32비트 정수형 메시지 사용
#include <ArduinoOTA.h>                // WiFi를 이용한 무선 코드 업로드 기능

// ===== 네트워크 설정 =====
char ssid[]     = "YOUR_WIFI_SSID";       // 연결할 WiFi 이름 (2.4GHz)
char password[] = "YOUR_WIFI_PASSWORD";   // 연결할 WiFi 비밀번호
char agent_ip[] = "192.168.0.188";        // micro-ROS Agent가 실행되는 PC의 접속 IP
const uint16_t AGENT_PORT = 8888;         // micro-ROS Agent의 UDP 통신 포트

// ===== LED 핀 =====
#define LED_GPIO_NUM 4                // ESP32-CAM 내장 플래시 LED 제어 핀 (GPIO 4)
const float BRIGHT_SCALE = 25.5;      // 입력 밝기 1단계당 PWM 변환 비율 (10단계 = 255)
// PWM 설정: analogWrite 기본값(약 1kHz)은 귀에 들리는 소리라 LED 회로에서 삐 소리가 남
//           -> 20kHz로 직접 설정하여 가청 소음 감소
const int LED_PWM_CH   = 7;           // LED 제어에 사용할 LEDC 채널 7 설정 (카메라의 채널 0과 충돌 방지)
const int LED_PWM_FREQ = 20000;       // LED 제어용 PWM 주파수를 20kHz로 설정
const int LED_PWM_BITS = 8;           // PWM 해상도를 8비트로 설정 (0~255)

rcl_allocator_t allocator;            // ROS2 객체 생성에 필요한 메모리 할당 관리자
rclc_support_t support;               // micro-ROS 통신 환경 및 컨텍스트 관리
rcl_node_t node;                      // ROS2 노드 객체
rcl_subscription_t led_sub;           // LED 밝기 제어 명령을 수신하는 Subscriber 객체
rclc_executor_t executor;             // 수신된 메시지의 콜백 함수를 실행하는 객체
std_msgs__msg__Int32 led_msg;          // 수신된 32비트 정수형 LED 밝기 메시지 저장 변수

enum State { WAITING_AGENT, AGENT_AVAILABLE, AGENT_CONNECTED, AGENT_DISCONNECTED }; // Agent 연결 상태 정의
State state = WAITING_AGENT;           // 초기 상태를 Agent 연결 대기 상태로 설정

#define RCCHECK(fn) { if ((fn) != RCL_RET_OK) return false; } // ROS2 함수 실행 실패 시 false 반환

// LED 밝기 쓰기 (0~255)
void led_set(int pwm) {                // PWM 값을 받아 LED 밝기를 제어하는 함수
  ledcWrite(LED_PWM_CH, pwm);          // LEDC 채널 7에 PWM 값 출력 (0 = 꺼짐, 255 = 최대 밝기)
}

// /rc_car/led를 받으면 실행
void led_callback(const void *msgin) { // ROS2 LED 제어 명령을 수신할 때 실행되는 콜백 함수
  const std_msgs__msg__Int32 *m = (const std_msgs__msg__Int32 *)msgin; // 수신 데이터를 32비트 정수형 메시지로 변환
  int level = m->data;                 // 수신된 메시지에서 LED 밝기 단계 추출
  if (level < 0)  level = 0;           // 밝기 단계가 0보다 작으면 0으로 제한
  if (level > 10) level = 10;          // 밝기 단계가 10보다 크면 10으로 제한
  int pwm = (int)(level * BRIGHT_SCALE); // 밝기 단계에 25.5를 곱하여 PWM 정수 값으로 변환
  led_set(pwm);                       // 변환된 PWM 값을 LED에 적용하여 밝기 조절
  Serial.printf("[RX] /rc_car/led = %d -> PWM %d\n", level, pwm); // 수신된 밝기 단계 및 변환된 PWM 값 출력
}

bool create_entities() {              // ROS2 LED 제어에 필요한 통신 객체들을 생성하는 함수
  allocator = rcl_get_default_allocator(); // 기본 메모리 할당 관리자 가져오기
  RCCHECK(rclc_support_init(&support, 0, NULL, &allocator)); // micro-ROS 통신 환경 초기화
  RCCHECK(rclc_node_init_default(&node, "led_sub", "", &support)); // led_sub 이름의 ROS2 노드 생성
  RCCHECK(rclc_subscription_init_default(&led_sub, &node, // LED 제어 명령을 수신하기 위한 Subscriber 생성
          ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Int32), "rc_car/led")); // Int32 형식의 rc_car/led 토픽 구독
  executor = rclc_executor_get_zero_initialized_executor(); // Executor 객체를 초기 상태로 설정
  RCCHECK(rclc_executor_init(&executor, &support.context, 1, &allocator)); // 메시지 처리 객체 초기화 (핸들 1개)
  RCCHECK(rclc_executor_add_subscription(&executor, &led_sub, &led_msg, &led_callback, ON_NEW_DATA)); // 새로운 메시지를 수신할 때 led_callback 함수 실행
  return true;                        // 모든 ROS2 통신 객체 생성 성공
}

void destroy_entities() {             // 생성된 ROS2 통신 객체들을 해제하는 함수
  rmw_context_t *rmw_context = rcl_context_get_rmw_context(&support.context); // 현재 micro-ROS 통신 컨텍스트 가져오기
  (void)rmw_uros_set_context_entity_destroy_session_timeout(rmw_context, 0); // Agent 응답을 기다리지 않고 통신 객체를 해제하도록 설정
  rcl_subscription_fini(&led_sub, &node); // LED 제어 명령을 수신하는 Subscriber 객체 해제
  rclc_executor_fini(&executor);       // 메시지 처리 객체 해제
  rcl_node_fini(&node);                // ROS2 노드 객체 해제
  rclc_support_fini(&support);         // micro-ROS 통신 환경 및 관련 자원 해제
}

void setup() {                        // ESP32 전원이 켜지거나 재시작할 때 한 번 실행
  Serial.begin(115200);               // 시리얼 통신 속도를 115200bps로 설정
  ledcSetup(LED_PWM_CH, LED_PWM_FREQ, LED_PWM_BITS); // LEDC 채널 7, 주파수 20kHz, 해상도 8비트로 PWM 초기화
  ledcAttachPin(LED_GPIO_NUM, LED_PWM_CH); // 플래시 LED 핀(GPIO 4)을 LEDC 채널 7에 연결
  led_set(0);                         // 초기 전원 인가 시 LED가 켜지지 않도록 PWM 값을 0으로 설정

  set_microros_wifi_transports(ssid, password, agent_ip, AGENT_PORT); // WiFi 연결 및 micro-ROS Agent 통신 환경 설정
  Serial.print("WiFi OK, ESP32 IP: "); // WiFi 연결 완료 메시지 출력
  Serial.println(WiFi.localIP());     // ESP32에 할당된 IP 주소 출력

  ArduinoOTA.setHostname("esp32-cam-ros"); // 무선 업로드 시 사용할 ESP32 호스트 이름 설정
  ArduinoOTA.setPassword("YOUR_OTA_PASSWORD"); // 무선 코드 업로드 시 사용할 인증 비밀번호 설정
  ArduinoOTA.onStart([]() { led_set(0); Serial.println("OTA 업로드 시작"); }); // 무선 업로드 시작 시 LED를 끄고 시작 메시지 출력
  ArduinoOTA.begin();                 // OTA 무선 코드 업로드 기능 활성화
}

void loop() {                         // setup() 실행 이후 반복적으로 실행되는 함수
  ArduinoOTA.handle();                // 무선 코드 업로드 요청이 있는지 확인하고 처리

  switch (state) {                    // 현재 micro-ROS Agent 연결 상태에 따라 동작
    case WAITING_AGENT:               // Agent 연결을 기다리는 상태
      if (rmw_uros_ping_agent(100, 1) == RMW_RET_OK) state = AGENT_AVAILABLE; // 100ms 제한 시간으로 Agent 응답을 1회 확인하고 성공하면 상태 변경
      else delay(200);                // Agent 응답이 없으면 200ms 대기 후 다시 확인
      break;                          // 현재 상태의 처리 종료
    case AGENT_AVAILABLE:             // Agent와 통신 가능한 상태
      if (create_entities()) { state = AGENT_CONNECTED; Serial.println("Agent 연결됨!"); } // ROS2 객체 생성 성공 시 연결 완료 상태로 변경
      else { destroy_entities(); state = WAITING_AGENT; } // 객체 생성 실패 시 자원 해제 후 연결 대기 상태로 변경
      break;                          // 현재 상태의 처리 종료
    case AGENT_CONNECTED: {           // Agent 연결이 완료되어 LED 제어 명령을 수신하는 상태
      static unsigned long last_ping = 0; // 마지막 Agent 연결 확인 시각 저장 (반복 실행 시에도 값 유지)
      if (millis() - last_ping > 1000) { // 마지막 연결 확인 후 1초가 지났는지 확인
        last_ping = millis();         // 현재 시각을 마지막 연결 확인 시각으로 갱신
        if (rmw_uros_ping_agent(100, 3) != RMW_RET_OK) { state = AGENT_DISCONNECTED; break; } // Agent 응답 확인 실패 시 연결 끊김 상태로 변경
      }
      rclc_executor_spin_some(&executor, RCL_MS_TO_NS(10)); // 최대 10ms 동안 메시지를 기다리고 수신 시 LED 제어 콜백 함수 실행
      break;                          // 현재 상태의 처리 종료
    }
    case AGENT_DISCONNECTED:           // Agent와 연결이 끊어진 상태
      Serial.println("Agent 끊김 -> LED 끄고 재연결 대기"); // 연결 끊김 및 재연결 대기 메시지 출력
      led_set(0);                     // 통신이 끊기면 LED의 PWM 값을 0으로 설정하여 끄기
      destroy_entities();             // 기존 ROS2 통신 객체 및 사용 자원 해제
      state = WAITING_AGENT;          // Agent 재연결을 위해 연결 대기 상태로 변경
      break;                          // 현재 상태의 처리 종료
  }
}
