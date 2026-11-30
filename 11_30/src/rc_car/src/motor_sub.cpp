#include <Arduino.h>   // Arduino 기본 함수 사용 (.cpp에서는 직접 선언)
// motor_sub (ESP32): /rc_car/cmd_vel을 ESP32가 직접 구독해서 모터 구동 (ESP32-CAM)
//   linear.x  > 0 : 전진    < 0 : 후진
//   angular.z > 0 : 좌회전  < 0 : 우회전
//   모두 0        : 정지
// 속도 = 받은 값(단계 1~10)의 크기 x 25.5 (1 -> 25, 4 -> 102, 10 -> 255 최대)
// 명령 1번에 MOVE_TIME_MS(2초) 동안만 움직이고 자동 정지 (신호가 끊겨도 안전)
//
// 보드: AI Thinker ESP32-CAM / ESP32 코어 2.0.17 / 파티션 Minimal SPIFFS (OTA용)
// 라이브러리: micro_ros_arduino (v2.0.8-jazzy, MTU 1400으로 재빌드한 버전)
// OTA: 호스트명 esp32-cam-ros -> ~/microros_ws/ota/ota_upload.sh로 무선 업로드

#include <micro_ros_arduino.h>          // ESP32에서 micro-ROS 통신 기능 사용
#include <rcl/rcl.h>                    // ROS2 기본 통신 및 노드 관리 기능
#include <rclc/rclc.h>                  // 임베디드 환경에서 ROS2 노드 및 구독자 생성
#include <rclc/executor.h>              // 수신된 ROS2 메시지 및 콜백 함수 처리
#include <rmw_microros/rmw_microros.h>  // micro-ROS Agent 연결 상태 확인 및 관리
#include <geometry_msgs/msg/twist.h>    // 선속도 및 각속도 메시지 사용
#include <ArduinoOTA.h>                // WiFi를 이용한 무선 코드 업로드 기능

// ===== 네트워크 설정 =====
char ssid[]     = "YOUR_WIFI_SSID";       // 연결할 WiFi 이름 (2.4GHz)
char password[] = "YOUR_WIFI_PASSWORD";   // 연결할 WiFi 비밀번호
char agent_ip[] = "192.168.0.188";         // micro-ROS Agent가 실행되는 PC의 접속 IP
const uint16_t AGENT_PORT = 8888;         // micro-ROS Agent의 UDP 통신 포트

// ===== 모터 핀 (Keyestudio 원본과 동일) =====
#define MOTOR_R_PIN_1 14  // 오른쪽 모터 제어 핀 1 (GPIO 14)
#define MOTOR_R_PIN_2 15  // 오른쪽 모터 제어 핀 2 (GPIO 15)
#define MOTOR_L_PIN_1 13  // 왼쪽 모터 제어 핀 1 (GPIO 13)
#define MOTOR_L_PIN_2 12  // 왼쪽 모터 제어 핀 2 (GPIO 12)
#define LED_GPIO_NUM  4   // ESP32-CAM 내장 플래시 LED 제어 핀

const float SPEED_SCALE = 25.5;          // 입력 속도 1단계당 PWM 변환 비율
int motor_speed = 102;                   // 초기 속도 설정 (PWM 범위 0~255)
const unsigned long MOVE_TIME_MS = 2000; // 명령 한 번당 모터 동작 시간 (2000ms = 2초)

rcl_allocator_t allocator;             // ROS2 객체 생성에 필요한 메모리 할당 관리자
rclc_support_t support;                // micro-ROS 통신 환경 및 컨텍스트 관리
rcl_node_t node;                       // ROS2 노드 객체
rcl_subscription_t cmd_sub;            // 이동 명령을 수신하는 구독자 객체
rclc_executor_t executor;              // 수신된 메시지의 콜백 함수를 실행하는 객체
geometry_msgs__msg__Twist cmd_msg;     // 수신된 선속도 및 각속도 메시지 저장 변수

unsigned long stop_at = 0;             // 모터가 자동으로 정지해야 하는 시각 (0이면 정지 상태)

enum State { WAITING_AGENT, AGENT_AVAILABLE, AGENT_CONNECTED, AGENT_DISCONNECTED }; // Agent 연결 상태 정의
State state = WAITING_AGENT;            // 초기 상태를 Agent 연결 대기 상태로 설정

#define RCCHECK(fn) { if ((fn) != RCL_RET_OK) return false; } // ROS2 함수 실행 실패 시 false 반환

// 모터 4개 핀에 PWM 값 쓰기 (R1, R2, L1, L2)
void motor(int r1, int r2, int l1, int l2) { // 각 모터 제어 핀에 PWM 값을 전달하는 함수
  analogWrite(MOTOR_R_PIN_1, r1);       // 오른쪽 모터 제어 핀 1에 PWM 출력
  analogWrite(MOTOR_R_PIN_2, r2);       // 오른쪽 모터 제어 핀 2에 PWM 출력
  analogWrite(MOTOR_L_PIN_1, l1);       // 왼쪽 모터 제어 핀 1에 PWM 출력
  analogWrite(MOTOR_L_PIN_2, l2);       // 왼쪽 모터 제어 핀 2에 PWM 출력
}
void car_forward()  { motor(0, motor_speed, motor_speed, 0); } // 양쪽 모터를 전진 방향으로 회전
void car_backward() { motor(motor_speed, 0, 0, motor_speed); } // 양쪽 모터를 후진 방향으로 회전
void car_left()     { motor(0, motor_speed, 0, motor_speed); } // 오른쪽 전진, 왼쪽 후진으로 좌회전
void car_right()    { motor(motor_speed, 0, motor_speed, 0); } // 오른쪽 후진, 왼쪽 전진으로 우회전

// 받은 값 크기 -> PWM 속도 (0~255)
int to_speed(float v) {                 // 수신된 속도 값을 PWM 값으로 변환하는 함수
  int sp = (int)(fabs(v) * SPEED_SCALE); // 절댓값을 구한 뒤 25.5를 곱하여 PWM 정수 값으로 변환
  if (sp > 255) sp = 255;               // PWM 값이 최대 범위인 255를 초과하지 않도록 제한
  return sp;                            // 변환된 PWM 속도 값 반환
}
void car_stop() { motor(0, 0, 0, 0); stop_at = 0; } // 모든 모터 출력을 0으로 설정하고 정지 예약 초기화

// /rc_car/cmd_vel을 받으면 실행
void cmd_callback(const void *msgin) {  // ROS2 이동 명령을 수신할 때 실행되는 콜백 함수
  const geometry_msgs__msg__Twist *m = (const geometry_msgs__msg__Twist *)msgin; // 수신 데이터를 Twist 메시지 형식으로 변환
  const char *action;                   // 현재 차량의 이동 방향을 저장하는 문자열 포인터
  float v = (m->linear.x != 0) ? m->linear.x : m->angular.z; // 선속도가 0이 아니면 선속도, 아니면 각속도 사용
  motor_speed = to_speed(v);           // 수신된 속도를 PWM 값으로 변환하여 저장
  if      (m->linear.x  > 0) { car_forward();  action = "forward"; }  // 선속도가 양수이면 전진
  else if (m->linear.x  < 0) { car_backward(); action = "backward"; } // 선속도가 음수이면 후진
  else if (m->angular.z > 0) { car_left();     action = "left"; }     // 각속도가 양수이면 좌회전
  else if (m->angular.z < 0) { car_right();    action = "right"; }    // 각속도가 음수이면 우회전
  else                       { car_stop();     action = "stop"; }     // 선속도와 각속도가 모두 0이면 정지

  if (strcmp(action, "stop") != 0) stop_at = millis() + MOVE_TIME_MS; // 이동 명령이면 현재 시각부터 2초 후 정지하도록 설정
  Serial.printf("[RX] linear.x=%.2f angular.z=%.2f -> %s (speed %d)\n", m->linear.x, m->angular.z, action, motor_speed); // 수신 명령, 이동 방향 및 PWM 속도 출력
}

bool create_entities() {               // ROS2 통신에 필요한 객체들을 생성하는 함수
  allocator = rcl_get_default_allocator(); // 기본 메모리 할당 관리자 가져오기
  RCCHECK(rclc_support_init(&support, 0, NULL, &allocator)); // micro-ROS 통신 환경 초기화
  RCCHECK(rclc_node_init_default(&node, "motor_sub", "", &support)); // motor_sub 이름의 ROS2 노드 생성
  RCCHECK(rclc_subscription_init_default(&cmd_sub, &node, // 이동 명령 수신을 위한 구독자 생성
          ROSIDL_GET_MSG_TYPE_SUPPORT(geometry_msgs, msg, Twist), "rc_car/cmd_vel")); // Twist 형식의 rc_car/cmd_vel 토픽 구독
  executor = rclc_executor_get_zero_initialized_executor(); // Executor 객체를 초기 상태로 설정
  RCCHECK(rclc_executor_init(&executor, &support.context, 1, &allocator)); // 메시지 처리 객체 초기화 (핸들 1개)
  RCCHECK(rclc_executor_add_subscription(&executor, &cmd_sub, &cmd_msg, &cmd_callback, ON_NEW_DATA)); // 새로운 메시지를 수신할 때 콜백 함수 실행
  return true;                         // 모든 ROS2 객체 생성 성공
}

void destroy_entities() {              // 생성된 ROS2 통신 객체들을 해제하는 함수
  rmw_context_t *rmw_context = rcl_context_get_rmw_context(&support.context); // 현재 micro-ROS 통신 컨텍스트 가져오기
  (void)rmw_uros_set_context_entity_destroy_session_timeout(rmw_context, 0); // Agent 응답을 기다리지 않고 객체를 해제하도록 설정
  rcl_subscription_fini(&cmd_sub, &node); // ROS2 구독자 객체 해제
  rclc_executor_fini(&executor);       // 메시지 처리 객체 해제
  rcl_node_fini(&node);                // ROS2 노드 객체 해제
  rclc_support_fini(&support);         // micro-ROS 통신 환경 및 관련 자원 해제
}

void setup() {                         // ESP32 전원이 켜지거나 재시작할 때 한 번 실행
  Serial.begin(115200);                // 시리얼 통신 속도를 115200bps로 설정
  pinMode(MOTOR_R_PIN_1, OUTPUT);       // 오른쪽 모터 제어 핀 1을 출력으로 설정
  pinMode(MOTOR_R_PIN_2, OUTPUT);       // 오른쪽 모터 제어 핀 2를 출력으로 설정
  pinMode(MOTOR_L_PIN_1, OUTPUT);       // 왼쪽 모터 제어 핀 1을 출력으로 설정
  pinMode(MOTOR_L_PIN_2, OUTPUT);       // 왼쪽 모터 제어 핀 2를 출력으로 설정
  pinMode(LED_GPIO_NUM, OUTPUT);        // 내장 LED 핀을 출력으로 설정
  digitalWrite(LED_GPIO_NUM, LOW);     // 내장 LED 끄기
  car_stop();                          // 초기 전원 인가 시 차량이 움직이지 않도록 정지

  set_microros_wifi_transports(ssid, password, agent_ip, AGENT_PORT); // WiFi 연결 및 micro-ROS Agent 통신 환경 설정
  Serial.print("WiFi OK, ESP32 IP: ");  // WiFi 연결 완료 메시지 출력
  Serial.println(WiFi.localIP());      // ESP32에 할당된 IP 주소 출력

  ArduinoOTA.setHostname("esp32-cam-ros"); // 무선 업로드 시 사용할 ESP32 호스트 이름 설정
  ArduinoOTA.setPassword("YOUR_OTA_PASSWORD"); // 무선 코드 업로드 시 사용할 인증 비밀번호 설정
  ArduinoOTA.onStart([]() { car_stop(); Serial.println("OTA 업로드 시작"); }); // 무선 업로드 시작 시 안전을 위해 모터 정지
  ArduinoOTA.begin();                  // OTA 무선 코드 업로드 기능 활성화
}

void loop() {                          // setup() 실행 이후 반복적으로 실행되는 함수
  ArduinoOTA.handle();                 // 무선 코드 업로드 요청이 있는지 확인하고 처리

  // 2초 지나면 자동 정지
  if (stop_at != 0 && (long)(millis() - stop_at) >= 0) { // 정지 예약이 존재하고 예약된 시각에 도달했는지 확인
    car_stop();                        // 설정된 이동 시간이 지나면 모든 모터 정지
    Serial.println("자동 정지");       // 시리얼 모니터에 자동 정지 메시지 출력
  }

  switch (state) {                     // 현재 micro-ROS Agent 연결 상태에 따라 동작
    case WAITING_AGENT:                // Agent 연결을 기다리는 상태
      if (rmw_uros_ping_agent(100, 1) == RMW_RET_OK) state = AGENT_AVAILABLE; // 100ms 제한 시간으로 Agent 응답을 1회 확인하고 성공하면 상태 변경
      else delay(200);                 // Agent 응답이 없으면 200ms 대기 후 다시 확인
      break;                           // 현재 상태의 처리 종료
    case AGENT_AVAILABLE:              // Agent와 통신 가능한 상태
      if (create_entities()) { state = AGENT_CONNECTED; Serial.println("Agent 연결됨!"); } // ROS2 객체 생성 성공 시 연결 완료 상태로 변경
      else { destroy_entities(); state = WAITING_AGENT; } // 객체 생성 실패 시 자원 해제 후 연결 대기 상태로 변경
      break;                           // 현재 상태의 처리 종료
    case AGENT_CONNECTED: {            // Agent 연결이 완료되어 메시지를 수신하는 상태
      static unsigned long last_ping = 0; // 마지막 Agent 연결 확인 시각을 저장 (반복 실행 시에도 값 유지)
      if (millis() - last_ping > 1000) { // 마지막 연결 확인 후 1초가 지났는지 확인
        last_ping = millis();          // 현재 시각을 마지막 연결 확인 시각으로 갱신
        if (rmw_uros_ping_agent(100, 3) != RMW_RET_OK) { state = AGENT_DISCONNECTED; break; } // Agent 응답 확인 실패 시 연결 끊김 상태로 변경
      }
      rclc_executor_spin_some(&executor, RCL_MS_TO_NS(10)); // 최대 10ms 동안 ROS2 메시지를 확인하고 수신 시 콜백 함수 실행
      break;                           // 현재 상태의 처리 종료
    }
    case AGENT_DISCONNECTED:            // Agent와 연결이 끊어진 상태
      Serial.println("Agent 끊김 -> 정지 후 재연결 대기"); // 연결 끊김 및 재연결 대기 메시지 출력
      car_stop();                      // 통신이 끊기면 안전을 위해 모든 모터 정지
      destroy_entities();              // 기존 ROS2 통신 객체 및 사용 자원 해제
      state = WAITING_AGENT;           // Agent 재연결을 위해 연결 대기 상태로 변경
      break;                           // 현재 상태의 처리 종료
  }
}
