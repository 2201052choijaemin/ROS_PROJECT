# 🚗 ESP32-CAM RC카 — ROS 2 + micro-ROS로 PC에서 무선 조종하기

> PC 키보드로 **바퀴(모터)** 를 움직이고, **플래시 LED** 밝기를 바꾸고, RC카 카메라의 **실시간 화면**을 PC 창에서 보는 프로젝트입니다.
> PC와 RC카는 **Wi-Fi**로 연결되고, 둘 다 **ROS 2 노드**로 동작해서 ROS 2의 **토픽(발행/구독)** 으로 대화합니다.

https://github.com/2201052choijaemin/ROS_PROJECT/raw/main/RC_CAR/media/full_demo.mp4

<!-- ▲ 전체 동작 영상: GitHub 웹 편집기에서 media/full_demo.mp4 를 이 자리에 끌어다 놓으면 README 안에서 바로 재생됩니다 -->

| 항목 | 내용 |
|---|---|
| 주제 | ESP32-CAM 기반 RC카를 **ROS 2 + micro-ROS**로 무선 제어하고, 카메라 영상을 실시간으로 받아 보기 |
| 노드 | PC: **`rc_car_pub`** (C++, rclcpp) · RC카(ESP32): **`rc_car_sub`** (C, micro-ROS rclc) — **노드 2개** |
| 토픽 | `/rc_car/cmd_vel` (모터) · `/rc_car/led` (LED) · `/rc_car/image/compressed` (카메라) — **토픽 3개** |
| 결과 | 전진·후진·좌회전·우회전 + 속도 10단계 · LED 켜기/끄기 + 밝기 10단계 · **800×600 화면 1초에 10장 (10Hz)** |
| 환경 | Windows 11 + WSL2 Ubuntu 24.04 (mirrored) + ROS 2 Jazzy · micro-ROS (micro_ros_arduino 2.0.8-jazzy) |

---

## 📑 목차

1. [먼저 알아 둘 기법 — ROS 2 · micro-ROS · Agent · mirrored](#1-먼저-알아-둘-기법)
2. [전체 시스템 블럭도](#2-전체-시스템-블럭도)
3. [부품 구성](#3-부품-구성)
4. [PWM이란? (모터·LED 공통)](#4-pwm이란-모터led-공통)
5. [기능 ① 모터 — 키보드로 바퀴 움직이기](#5-기능--모터)
6. [기능 ② LED — 키보드로 밝기 바꾸기](#6-기능--led)
7. [기능 ③ 실시간 화면 — 카메라 영상 PC로 받기](#7-기능--실시간-화면)
8. [통합 — 노드 1개로 합치기 + 전체 코드](#8-통합--노드-1개로-합치기)
9. [실행 방법 + 확인 명령어](#9-실행-방법--확인-명령어)
10. [전체 동작 영상](#10-전체-동작-영상)
11. [앞으로 할 것 (업그레이드 계획)](#11-앞으로-할-것)
12. [폴더 구성 + 따라 하기](#12-폴더-구성--따라-하기)

---

## 1. 먼저 알아 둘 기법

<p align="center"><img src="images/00_concepts.png" width="100%"></p>

| 기법 | 한 줄 설명 | 이 프로젝트에서 쓴 이유 (근거) |
|---|---|---|
| **ROS 2** | 로봇 프로그램(노드)끼리 **토픽**으로 메시지를 주고받게 해 주는 미들웨어 | 모터·LED·카메라를 **서로 독립된 토픽**으로 나누면, 하나를 고쳐도 나머지가 영향을 안 받고 `ros2 topic` 명령으로 바로 확인할 수 있다. 나중에 YOLO·자율주행 노드를 **토픽만 구독해서** 붙일 수 있다 |
| **micro-ROS** | ESP32 같은 **작은 보드용 ROS 2** (C 언어, rclc) | ESP32는 RAM 520KB라 PC용 ROS 2(DDS)를 못 돌린다. micro-ROS를 쓰면 **ESP32 안에서 진짜 ROS 노드**가 돌아서, PC에서 `ros2 node list`에 RC카가 **노드로 보인다** |
| **micro-ROS Agent** | ESP32(XRCE-DDS) ↔ PC(DDS) 사이 **통역 프로그램** (노드 아님) | ESP32가 말하는 가벼운 XRCE-DDS를 ROS 2가 알아듣는 DDS로 바꿔 준다. 이게 있어야 ESP32 노드가 ROS 2 네트워크에 참여한다 |
| **WSL2 mirrored** | WSL(Ubuntu)이 Windows와 **같은 IP**를 쓰게 하는 설정 | 기본(NAT) WSL은 PC 안 가상망(172.x)에 있어 ESP32가 Agent를 못 찾는다. mirrored면 ESP32가 **PC IP(192.168.0.188)** 로 바로 접속 |
| **OTA** | Wi-Fi로 펌웨어 업로드 | RC카가 바닥을 돌아다니므로 매번 USB를 꽂을 수 없다. 처음 1번만 USB, 그 뒤로는 무선 |

<details>
<summary><b>📮 비유로 이해하기 (택배)</b></summary>

- **토픽** = 택배 주소 (`/rc_car/led`). 보내는 사람은 주소만 적고, 받는 사람은 그 주소만 지켜본다 → 서로를 몰라도 된다.
- **메시지 타입** = 상자 모양. 주소가 같아도 상자 모양(Twist / Int32 / CompressedImage)이 다르면 못 받는다.
- **발행(Publisher)** = 택배 보내기, **구독(Subscriber)** = 택배 받기, **콜백** = 택배가 오면 자동으로 뜯어 보는 사람.
- **Agent** = 국제 택배 통관. ESP32 나라의 작은 상자(XRCE-DDS)를 ROS 2 나라의 상자(DDS)로 바꿔 준다.
- **QoS reliable** = 등기 우편. 빠진 조각이 있으면 다시 보낸다 (사진처럼 조각이 많은 큰 메시지에 필요).
</details>

---

## 2. 전체 시스템 블럭도

<p align="center"><img src="images/01_system_block.png" width="100%"></p>

**보라 실선 = ROS 노드 1개.** PC에 노드 1개(`rc_car_pub`), RC카에 노드 1개(`rc_car_sub`)가 있고, 둘은 **토픽 3개**로 연결됩니다.

| 순서 | 모터 / LED (PC → RC카) | 실시간 화면 (RC카 → PC) |
|---|---|---|
| 1 | PC 키보드 입력 (`f`, `m 3`, `o`, `L 3` …) | ESP32 타이머가 100ms마다 깨어남 |
| 2 | `rc_car_pub`이 Twist / Int32 **발행** | OV2640이 찍은 **JPEG** 1장을 꺼냄 |
| 3 | **Agent**가 XRCE-DDS 패킷으로 바꿔 Wi-Fi(UDP 8888) 전송 | `rc_car_sub`이 CompressedImage **발행** → 1.4KB 조각으로 Wi-Fi 전송 |
| 4 | ESP32 `rc_car_sub`의 **콜백** 실행 | **Agent**가 조각을 합쳐 ROS 2 토픽에 올림 |
| 5 | GPIO에 **PWM** → 바퀴 회전 / LED 밝기 | `rc_car_pub`의 콜백이 JPEG를 풀어 **창에 표시** |

> **이름에 대해:** 처음에는 "PC가 명령을 발행(pub), RC카가 구독(sub)"한다는 뜻으로 이름을 붙였습니다. 카메라를 합친 뒤에는 **`rc_car_sub`도 사진을 발행**하고 **`rc_car_pub`도 사진을 구독**합니다. 즉 두 노드 모두 발행과 구독을 같이 하고, 이름은 **"명령 기준"** 이라고 보면 됩니다.

---

## 3. 부품 구성

<p align="center"><img src="images/02_parts.png" width="100%"></p>

| 부품 | 개수 | 역할 | 고른 이유 |
|---|---|---|---|
| **ESP32-CAM (AI Thinker)** | 1 | RC카 두뇌 + 카메라(OV2640) + 플래시 LED(GPIO 4) + Wi-Fi | 카메라·Wi-Fi·LED가 **한 보드에** 있고, micro-ROS(Arduino)를 지원 |
| **L298N 모터 드라이버** | 1 | ESP32의 약한 신호(3.3V)를 받아 배터리 전기로 모터를 돌림 | ESP32 핀은 수십 mA라 모터를 직접 못 돌림. 입력 4개로 **좌우 모터 방향 + 세기** 제어 |
| **DC 기어 모터 + 바퀴** | 2 | 왼쪽 / 오른쪽 구동 | 좌우를 따로 돌리면 전진·후진·**제자리 회전** 가능 (차동 구동) |
| **18650 배터리 상자** | 1 | 모터 + ESP32 전원 | 선 없이 돌아다니기 위해 |
| **외부 안테나** | 1 | Wi-Fi 신호 강화 | 사진(약 30KB)을 1초에 10장 보내야 해서 신호가 약하면 끊김 |
| 아크릴 차체 · 바퀴 | 1세트 | 몸체 | Keyestudio ESP32-CAM 로봇카 키트 |
| PC + 2.4GHz 공유기 | — | ROS 2 실행 + 같은 네트워크 | ESP32는 **2.4GHz만** 지원 |

**핀 연결 (ESP32 → 어디로)**

| ESP32 핀 | 연결 | 용도 | 코드 |
|---|---|---|---|
| `GPIO 14`, `GPIO 15` | L298N 오른쪽 모터 입력 | 오른쪽 바퀴 방향 + PWM | `MOTOR_R_PIN_1/2` |
| `GPIO 13`, `GPIO 12` | L298N 왼쪽 모터 입력 | 왼쪽 바퀴 방향 + PWM | `MOTOR_L_PIN_1/2` |
| `GPIO 4` | 플래시 LED (보드에 붙어 있음) | 밝기 PWM | `LED_PIN` |
| 카메라 전용 16핀 | OV2640 (보드에 붙어 있음) | 사진 데이터 | `Y2~Y9, XCLK, PCLK …` |

> 카메라와 LED는 보드 안에서 이미 연결되어 있어서, 직접 연결하는 선은 **모터 신호 4개 + 전원**뿐입니다. 카메라가 쓰는 핀을 빼면 남는 핀이 거의 없어서 모터에 **12 · 13 · 14 · 15** 를 썼습니다.

---

## 4. PWM이란? (모터·LED 공통)

<p align="center"><img src="images/03_pwm.png" width="100%"></p>

ESP32 핀은 **켜짐(3.3V) / 꺼짐(0V)** 두 가지만 낼 수 있습니다. 그래서 "반만 세게"를 만들려면 **아주 빠르게 켰다 껐다** 하면서 **켜진 시간의 비율(듀티비)** 을 바꿉니다. 모터는 이 평균만큼 힘을 내고, LED는 평균만큼 밝게 보입니다.

- 값 범위: **0 ~ 255** (8비트). 255 = 항상 켜짐(100%).
- 이 프로젝트의 단계: **PWM = 단계 × 25.5** → 10단계 = 255. 사람이 쓰기 쉬운 **1~10단계**를 ESP32가 PWM으로 바꿉니다.

| 단계 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|---|
| **PWM** | 25 | 51 | **76** | 102 | 127 | 153 | 178 | 204 | 229 | 255 |
| 듀티비 | 10% | 20% | 30% | 40% | 50% | 60% | 70% | 80% | 90% | 100% |

| | 모터 | LED |
|---|---|---|
| 핀 | GPIO 12 · 13 · 14 · 15 | GPIO 4 |
| 주파수 | **1kHz** (`analogWrite` 기본값) | **20kHz** (`ledcSetup`) |
| 채널 (LEDC) | 자동 배정 | **7번** (고정) |
| 처음 단계 | **3단계 (PWM 76)** | **1단계 (PWM 25)** |

---

## 5. 기능 ① 모터

### 5-1. 블럭도 (오른쪽 칸 = 실제 동작)

<p align="center"><img src="media/motor_block.gif" width="100%"></p>

### 5-2. 어떻게 통신하나

| 단계 | 어디서 | 무엇을 | 코드 |
|---|---|---|---|
| ① | PC `rc_car_pub` | `f` 입력 → `Twist.linear.x = +3` | `send_motor()` |
| ② | PC → Agent | `/rc_car/cmd_vel` 토픽에 **발행** (QoS: KeepLast 10) | `cmd_pub_->publish()` |
| ③ | Agent → ESP32 | XRCE-DDS 패킷으로 Wi-Fi UDP 8888 | (Agent) |
| ④ | ESP32 `rc_car_sub` | 새 메시지 → `cmd_callback()` 실행 | `rclc_executor_add_subscription` |
| ⑤ | ESP32 → L298N | 부호로 방향, `|값| × 25.5`로 PWM → `analogWrite` | `to_speed()`, `motor()` |
| ⑥ | ESP32 | **2초 뒤 자동 정지** | `loop()`의 `stop_at` 검사 |

**방향 = 어느 핀에 PWM을 주느냐** (L298N은 입력 2개 중 한쪽만 켜지면 그 방향으로 돔)

| 키 | 보내는 값 | 오른쪽 (14, 15) | 왼쪽 (13, 12) | 결과 |
|---|---|---|---|---|
| `f` | `linear.x = +속도` | (0, PWM) | (PWM, 0) | 전진 |
| `b` | `linear.x = −속도` | (PWM, 0) | (0, PWM) | 후진 |
| `l` | `angular.z = +속도` | (0, PWM) | (0, PWM) | 제자리 좌회전 (좌우 반대로) |
| `r` | `angular.z = −속도` | (PWM, 0) | (PWM, 0) | 제자리 우회전 |
| `s` | 모두 0 | (0, 0) | (0, 0) | 정지 |
| `m 숫자` | (발행 안 함) | | | 다음 명령의 속도 단계 1~10 |

### 5-3. 코드 — RC카(ESP32) 쪽 `rc_car_sub.cpp`의 모터 부분

색 = 종류 (**초록 = 통신**, **주황 = 하드웨어 핀**, **파랑 = 동작 계산**, **분홍 = 시간·안전**) · 왼쪽 숫자 = [실제 파일](src/rc_car/src/rc_car_sub.cpp)의 줄 번호 · 그 사이 줄은 접어 둠

<p align="center"><img src="images/code_motor_sub.png" width="100%"></p>

### 5-4. 코드 — PC 쪽 `rc_car_pub.cpp`의 모터 부분

<p align="center"><img src="images/code_motor_pub.png" width="100%"></p>

### 5-5. 이렇게 정한 이유 (근거)

| 정한 것 | 값 | 근거 |
|---|---|---|
| 단계 → PWM | **× 25.5** | 255(최대) ÷ 10단계. 사람은 1~10, 보드는 0~255로 쓰게 나눔 |
| 1단계는 안 움직임 | PWM 25 | PWM 25(10%)는 모터 **정지 마찰 + 기어 저항**을 못 이긴다 (윙 소리만 남). 측정해 보니 **2단계(51)부터** 움직임. 단계 공식은 그대로 두고 1단계를 "거의 정지"로 사용 |
| 처음 속도 | **3단계 (76)** | 4단계부터는 촬영 화면 밖으로 금방 나감. 3단계가 확실히 움직이면서 화면 안에서 보기 좋음 |
| 오른쪽 보정 | **RIGHT_GAIN = 0.93** | 같은 PWM에도 오른쪽 모터가 조금 더 세서 직진하면 한쪽으로 휨. 기본 속도(3단계)에서 직접 달려 보며 조금씩 바꿔서 **똑바로 가는 값** 0.93을 찾음 (너무 낮추면 반대로 왼쪽이 세짐). 모터 힘 차이는 속도마다 달라서 다른 단계에서는 조금 휠 수 있음 → 근본 해결은 **엔코더**(11장) |
| 자동 정지 | **2초** | Wi-Fi가 끊기거나 `s`를 못 보내도 RC카가 계속 달리지 않게 하는 **안전장치**. 키 1번 = 2초 이동 |
| 연결 끊김 시 | 정지 | Agent ping 3번 연속 실패 → `safe_off()` (모터 정지 + LED 끄기) |
| PWM 주파수 | 1kHz | `analogWrite` 기본값. L298N이 따라갈 수 있는 범위(수 kHz 이하) 안이라 그대로 사용 |
| 메시지 타입 | `geometry_msgs/Twist` | ROS 2에서 이동 명령의 **표준 타입** (`linear.x` = 앞뒤, `angular.z` = 회전). 나중에 자율주행 노드가 그대로 쓸 수 있음 |

---

## 6. 기능 ② LED

### 6-1. 블럭도 (오른쪽 칸 = 실제 동작)

<p align="center"><img src="media/led_block.gif" width="100%"></p>

영상 순서: **꺼짐 → `o` 켜기 (1단계) → `L 3` 밝게 → `L 1` 어둡게 → `x` 끄기**

### 6-2. 어떻게 통신하나

| 단계 | 어디서 | 무엇을 | 코드 |
|---|---|---|---|
| ① | PC `rc_car_pub` | `o` → 지금 단계(처음 1), `x` → 0, `L 3` → 3 | `send_led()`, `set_led_level()` |
| ② | PC → Agent | `/rc_car/led` 토픽에 `Int32` **발행** | `led_pub_->publish()` |
| ③ | Agent → ESP32 | Wi-Fi UDP 8888 | (Agent) |
| ④ | ESP32 `rc_car_sub` | `led_callback()` → 0~10으로 자르고 × 25.5 | `led_set()` |
| ⑤ | ESP32 → LED | `ledcWrite(7번 채널, PWM)` → GPIO 4 | |

| 키 | 보내는 값 (data) | PWM | LED |
|---|---|---|---|
| `x` | 0 | 0 | 꺼짐 |
| `o` | 1 (처음) | 25 | 켜짐 (은은하게) |
| `L 3` | 3 | 76 | 밝아짐 |
| `L 1` | 1 | 25 | 어두워짐 |
| `L 10` | 10 | 255 | 최대 밝기 |

> `L 숫자`는 LED가 **켜져 있을 때만** 바로 보냅니다. 꺼져 있으면 단계만 기억했다가 `o`를 누를 때 그 단계로 켭니다.

### 6-3. 코드 — RC카(ESP32) 쪽 LED 부분

<p align="center"><img src="images/code_led_sub.png" width="100%"></p>

### 6-4. 코드 — PC 쪽 LED 부분

<p align="center"><img src="images/code_led_pub.png" width="100%"></p>

### 6-5. 이렇게 정한 이유 (근거)

| 정한 것 | 값 | 근거 |
|---|---|---|
| 메시지 타입 | `std_msgs/Int32` | 보낼 것이 **숫자 1개(단계)** 뿐이라 가장 단순한 타입 |
| 처음 밝기 | **1단계** | 플래시 LED가 매우 밝아서 눈부심 방지 + 전류 절약 |
| PWM 주파수 | **20kHz** | 1kHz로 하면 LED 회로에서 **삐— 소리**가 남 (사람 귀에 들리는 주파수). 20kHz는 사람이 못 듣는 영역 |
| LEDC 채널 | **7번** | 카메라가 LEDC **0번 채널**(카메라 클럭)을, 모터 `analogWrite`가 다른 채널을 쓴다. 겹치면 카메라나 모터가 고장 나서 **멀리 떨어진 7번**에 고정 |
| 단계 범위 | 0~10으로 자름 | 잘못된 값(예: 99)이 와도 255를 넘지 않게 |
| 끊김 시 | LED 끄기 | 연결이 끊긴 채 LED가 켜져 있으면 배터리 낭비 + 열 |

---

## 7. 기능 ③ 실시간 화면

### 7-1. 블럭도 (오른쪽 칸 = 실제 PC 화면)

<p align="center"><img src="media/camera_block.gif" width="100%"></p>

모터·LED와 **반대 방향**입니다: RC카(ESP32)가 **발행**하고 PC가 **구독**합니다.

### 7-2. 어떻게 통신하나

| 단계 | 어디서 | 무엇을 | 코드 |
|---|---|---|---|
| ① | ESP32 카메라 | OV2640이 찍고 **칩 안에서 JPEG 압축** (800×600, 품질 10, 약 30KB) | `camera_init()` |
| ② | ESP32 `rc_car_sub` | **10Hz 타이머**가 100ms마다 `timer_callback()` | `rclc_timer_init_default` |
| ③ | ESP32 → Agent | `CompressedImage`에 담아 `/rc_car/image/compressed` **발행** → **1.4KB 조각 약 20개**로 Wi-Fi 전송 (reliable: 빠지면 다시 보냄) | `publish_frame()` |
| ④ | Agent | 조각을 합쳐 ROS 2 토픽에 올림 | (Agent) |
| ⑤ | PC `rc_car_pub` | `image_callback()` → `imdecode` → `imshow` | |

### 7-3. 결과 — 화면과 Hz를 같이 녹화

| 실시간 화면 (PC 창) | `ros2 topic hz` (같은 시간) |
|---|---|
| <img src="media/camera_live.gif" width="100%"> | <img src="media/camera_hz.gif" width="100%"> |

### 7-4. 코드 — RC카(ESP32) 쪽 카메라 부분

<p align="center"><img src="images/code_cam_sub.png" width="100%"></p>

### 7-5. 코드 — PC 쪽 실시간 화면 부분

<p align="center"><img src="images/code_cam_pub.png" width="100%"></p>

### 7-6. 개선: "빠르지만 들쭉날쭉" → "10Hz로 일정하게"

처음 카메라 코드는 `loop()`에서 **쉬지 않고 계속** 사진을 보냈습니다. 평균은 14Hz로 빨랐지만 1초마다 **8장 ~ 21장**으로 들쭉날쭉해서 화면이 멈췄다 빨라졌다 했습니다. 그래서 아래처럼 바꿨습니다.

<p align="center"><img src="images/camera_hz_chart.png" width="100%"></p>

| 바꾼 것 | 전 | 후 | 이유 |
|---|---|---|---|
| 보내는 방법 | `loop()`에서 계속 | **rclc 타이머 10Hz** | 일정한 간격으로 보내야 화면이 고르게 나옴. 30KB × 10장 = 300KB/s 는 ESP32 Wi-Fi가 꾸준히 낼 수 있는 양 |
| 연결 확인 (ping) | 100ms × 3번 기다림 | **50ms × 1번**, 3번 연속 실패해야 끊김 | 확인하는 동안 사진 전송이 최대 0.3초 멈췄음 |
| micro-ROS 라이브러리 | 기본 (MTU 512) | **MTU 1400, 출력 history 16** 으로 다시 빌드 | 30KB를 512B 조각 60개 → **1.4KB 조각 약 20개**로 보내 오가는 횟수가 줄어듦 |
| heartbeat | 기본 | **10ms** | 빠진 조각을 알아채고 다시 보내는 주기가 짧아져 **멈춤(긴 간격)이 줄어듦** |
| 사진 시각 | 없음 | `header.stamp` (PC와 시계 맞춤) | PC에서 간격·지연을 정확히 측정하려고 |

| 측정 (60초) | 평균 Hz | 1초당 장수 | 간격 흔들림 (표준편차) | 가장 긴 간격 |
|---|---|---|---|---|
| 처음 코드 (`loop`에서 계속) | 13.94 | 8 ~ 21 | 55.9 ms | 309 ms |
| 타이머만 적용 | 9.92 | 8 ~ 13 | 50.4 ms | 343 ms |
| **최종 (타이머 + MTU 1400 + heartbeat 10ms)** | **10.30** | **9 ~ 12** | **23.2 ms** | 239 ms |
| 모터·LED 합친 최종 펌웨어 | 10.37 | 9 ~ 11 | 23.4 ms | 249 ms |
| 최종 3분 연속 (1878장) | 10.43 | 8 ~ 11 | 21.2 ms | 445 ms (1번) · **빠진 사진 0장** |

→ 평균을 14 → 10Hz로 **일부러 낮춘 대신**, 간격 흔들림을 **절반 이하(55.9 → 23.2ms)** 로 줄여 화면이 고르게 나옵니다. 자세한 측정은 [docs/CAMERA_HZ.md](docs/CAMERA_HZ.md).

<details>
<summary><b>📎 보충 설명 자료 (Hz를 볼 때 주의할 점 · 왜 이 방법을 골랐나)</b></summary>

**① `ros2 topic hz`의 max 값은 "지금까지 중 최대"입니다**
`ros2 topic hz`가 보여 주는 `max`는 창(window) 안에서 가장 긴 간격이라, 한 번 길게 멈춘 적이 있으면 그 값이 한동안 남아 있습니다. 그래서 평균(average rate)과 표준편차(std dev)를 같이 봐야 합니다.

**② 가끔 생기는 긴 간격 (예: 445ms 1번)은 Wi-Fi 재전송 때문**
무선은 다른 기기·벽·전자레인지 등의 간섭으로 조각이 빠질 수 있습니다. reliable QoS는 빠진 조각을 다시 보내므로 사진은 **빠지지 않고(3분간 0장 손실)** 도착하지만, 다시 보내는 동안 그 사진이 늦게 옵니다. 3분 측정에서 99%의 간격은 **165ms 이하**였습니다.

**③ 왜 best-effort(다시 안 보냄)를 안 썼나**
micro-ROS의 best-effort는 메시지 1개가 **MTU(1400B) 이하**여야 합니다. 사진은 약 30KB라 조각을 나눠야 하고, 조각 나누기는 reliable에서만 됩니다.

**④ 왜 동영상(H.264)이 아니라 JPEG 사진을 한 장씩?**
ESP32에는 **H.264 인코더가 없습니다.** 대신 OV2640 카메라 칩이 **JPEG 압축을 직접** 해 주므로 ESP32는 CPU를 거의 쓰지 않고 사진을 보낼 수 있습니다. ROS 2에도 JPEG을 담는 표준 타입(`sensor_msgs/CompressedImage`)이 있어서 PC에서 바로 풀어 볼 수 있습니다.

**⑤ 왜 800×600, 품질 10, 10Hz인가 (ESP32 한계 안에서 고른 값)**

| 한계 | 값 | 영향 |
|---|---|---|
| ESP32 Wi-Fi 실제 전송량 | 약 300 ~ 400 KB/s | 30KB × 10장 = 300KB/s 가 꾸준히 낼 수 있는 상한 근처 |
| 내부 RAM (DRAM) | 약 320KB | micro-ROS 출력 history를 32로 올리면 RAM이 넘쳐서 컴파일 실패 → **16** |
| 사진 버퍼 | PSRAM 4MB | 버퍼 2장 + `GRAB_LATEST` → 항상 **최신 사진** 전송 (늦은 사진을 쌓아 두지 않음) |

해상도별로 10Hz를 시험한 결과, 320×240은 더 안정적이었지만(흔들림 15.5ms) 화면이 너무 작았고, 640×480 / 800×600은 heartbeat 10ms를 적용하기 전엔 흔들림이 33 ~ 64ms였습니다. 최종 설정(800×600 + heartbeat 10ms)이 **화질과 안정성을 같이** 만족했습니다.
</details>

---

## 8. 통합 — 노드 1개로 합치기

처음에는 기능마다 코드를 **따로** 만들어 하나씩 이해했습니다 (모터 → LED → 카메라). 마지막에 RC카 쪽을 **노드 1개(`rc_car_sub`)**, PC 쪽을 **노드 1개(`rc_car_pub`)** 로 합쳤습니다.

| 합친 이유 | 설명 |
|---|---|
| ESP32 Wi-Fi 연결은 1개 | 펌웨어는 한 번에 하나만 올라가므로, 모터·LED·카메라가 **같은 Agent 연결**을 같이 써야 함 |
| 메모리 | 노드·연결을 1개로 하면 RAM을 아낄 수 있음 (micro-ROS 설정 `MAX_NODES = 1`) |
| PC도 창 1개 | 키보드로 조종하면서 **같은 창에서** 화면을 봐야 실제로 운전할 수 있음 |

### 8-1. RC카 쪽: 실행기(executor) 1개에 일 3개

```
rclc_executor_init(&executor, &support.context, 3, &allocator);   // 핸들 3개
  ├─ 구독  /rc_car/cmd_vel          → cmd_callback()   (모터)
  ├─ 구독  /rc_car/led              → led_callback()   (LED)
  └─ 타이머 100ms                    → timer_callback() → 사진 발행 (카메라)
loop(): rclc_executor_spin_some(10ms) → 도착한 명령 / 시간이 된 타이머를 차례로 실행
```

<p align="center"><img src="images/code_common_sub.png" width="100%"></p>

### 8-2. PC 쪽: 스레드 2개

`std::cin`은 **Enter를 누를 때까지 멈춰서 기다립니다.** 그동안에도 사진은 계속 와야 하므로, ROS 처리(`spin`)를 **별도 스레드**로 돌립니다.

| 스레드 | 하는 일 |
|---|---|
| 메인 스레드 | 키보드 입력 → `send_motor()` / `send_led()` → **발행** |
| spin 스레드 | 사진 도착 → `image_callback()` → 창에 표시 |

### 8-3. 전체 코드

<details>
<summary><b>📄 rc_car_sub.cpp — RC카(ESP32) 노드 전체 (323줄)</b></summary>

```cpp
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
```
</details>

<details>
<summary><b>📄 rc_car_pub.cpp — PC 노드 전체 (169줄)</b></summary>

```cpp
// rc_car_pub (PC): 모터 + LED + 실시간 화면을 합친 PC 쪽 노드 (ROS 2 노드 1개)
//   [발행] /rc_car/cmd_vel (geometry_msgs/Twist) <- 키보드 f b l r s, m 숫자   (motor_pub 과 같음)
//   [발행] /rc_car/led     (std_msgs/Int32)      <- 키보드 o x, L 숫자         (led_pub 과 같음)
//   [구독] /rc_car/image/compressed (sensor_msgs/CompressedImage) -> 창에 실시간 화면 (camera_sub 과 같음)
//
// 키보드 입력(std::cin)은 Enter 를 누를 때까지 기다리기 때문에,
// 그동안에도 사진을 받아서 화면에 띄우도록 ROS 처리(spin)는 별도 스레드에서 돌림.
//   메인 스레드: 키보드 입력 -> 발행
//   spin 스레드: 사진 도착 -> 압축 풀기 -> 창에 표시
#include "rclcpp/rclcpp.hpp"
#include "geometry_msgs/msg/twist.hpp"
#include "std_msgs/msg/int32.hpp"
#include "sensor_msgs/msg/compressed_image.hpp"
#include <opencv2/opencv.hpp>
#include <memory>
#include <iostream>
#include <thread>

class RcCarPub : public rclcpp::Node
{
public:
    RcCarPub() : Node("rc_car_pub")
    {
        auto qos_profile = rclcpp::QoS(rclcpp::KeepLast(10));
        // 발행 2개 (모터, LED)
        cmd_pub_ = create_publisher<geometry_msgs::msg::Twist>("/rc_car/cmd_vel", qos_profile);
        led_pub_ = create_publisher<std_msgs::msg::Int32>("/rc_car/led", qos_profile);
        // 구독 1개 (카메라). ESP32 쪽 발행자가 reliable 이므로 기본 QoS로 받음
        img_sub_ = create_subscription<sensor_msgs::msg::CompressedImage>(
            "/rc_car/image/compressed", qos_profile,
            std::bind(&RcCarPub::image_callback, this, std::placeholders::_1));
        // 창 가로 크기 (기본 480). 바꾸려면: ros2 run rc_car rc_car_pub --ros-args -p show_width:=640
        show_width_ = declare_parameter<int>("show_width", 480);
        last_ = now();
    }

    // ===== 모터: 키 -> Twist 발행 =====
    void send_motor(char key)
    {
        geometry_msgs::msg::Twist message;   // 기본값 0 = 정지
        if (key == 'f') message.linear.x = speed_;
        else if (key == 'b') message.linear.x = -speed_;
        else if (key == 'l') message.angular.z = speed_;
        else if (key == 'r') message.angular.z = -speed_;
        // 's' 는 모두 0 -> 정지
        cmd_pub_->publish(message);
        RCLCPP_INFO(get_logger(), "[모터] Publish: linear.x = %.2f, angular.z = %.2f",
            message.linear.x, message.angular.z);
    }
    // m 숫자: 모터 속도 단계 정하기 (1~10). 다음 주행 명령부터 적용
    void set_speed(int n)
    {
        if (n > 10) n = 10;
        if (n < 1) n = 1;
        speed_ = n;
        std::cout << "속도 " << n << "단계 (PWM " << int(n * 25.5) << "/255)" << std::endl;
    }

    // ===== LED: 키 -> Int32 발행 =====
    // o: 켜기 (지금 밝기 단계로), x: 끄기
    void send_led(char key)
    {
        std_msgs::msg::Int32 message;        // 기본값 0 = 끔
        if (key == 'o') { led_on_ = true;  message.data = level_; }
        else if (key == 'x') { led_on_ = false; message.data = 0; }
        led_pub_->publish(message);
        RCLCPP_INFO(get_logger(), "[LED] Publish: led = %d", message.data);
    }
    // L 숫자: LED 밝기 단계 정하기 (1~10). 켜져 있으면 바로 적용
    void set_led_level(int n)
    {
        if (n > 10) n = 10;
        if (n < 1) n = 1;
        level_ = n;
        std::cout << "밝기 " << n << "단계 (PWM " << int(n * 25.5) << "/255)" << std::endl;
        if (!led_on_) return;                // 꺼져 있으면 단계만 바꾸고 보내지 않음
        std_msgs::msg::Int32 message;
        message.data = level_;
        led_pub_->publish(message);
        RCLCPP_INFO(get_logger(), "[LED] Publish: led = %d", message.data);
    }

    // 종료 전: 차 멈추고 LED 끄기
    void stop_all()
    {
        cmd_pub_->publish(geometry_msgs::msg::Twist());
        led_pub_->publish(std_msgs::msg::Int32());
    }

private:
    // ===== 카메라: 사진 도착 -> 압축 풀기 -> 창에 표시 =====
    void image_callback(const sensor_msgs::msg::CompressedImage::SharedPtr msg)
    {
        // JPEG 바이트 -> OpenCV 이미지 (BGR)
        cv::Mat frame = cv::imdecode(msg->data, cv::IMREAD_COLOR);
        if (frame.empty()) {
            RCLCPP_WARN(get_logger(), "JPEG 해석 실패 (%zu 바이트)", msg->data.size());
            return;
        }

        // fps 계산 (1초마다 갱신)
        frames_++;
        double dt = (now() - last_).seconds();
        if (dt >= 1.0) {
            fps_ = frames_ / dt;
            frames_ = 0;
            last_ = now();
        }

        // 창 크기 맞추고 fps 글자 넣어서 표시
        cv::Mat view;
        double scale = (double)show_width_ / frame.cols;
        cv::resize(frame, view, cv::Size(), scale, scale,
                   scale < 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
        cv::putText(view, cv::format("%.1f fps  %dx%d", fps_, frame.cols, frame.rows),
                    cv::Point(10, 30), cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(0, 255, 0), 2);
        cv::imshow("rc_car camera", view);
        cv::waitKey(1);                      // 창 그리기 처리
    }

    rclcpp::Publisher<geometry_msgs::msg::Twist>::SharedPtr cmd_pub_;
    rclcpp::Publisher<std_msgs::msg::Int32>::SharedPtr led_pub_;
    rclcpp::Subscription<sensor_msgs::msg::CompressedImage>::SharedPtr img_sub_;
    double speed_ = 3.0;     // 처음 속도 3단계 (ESP32에서 x25.5 -> PWM 76)
    int level_ = 1;          // 처음 밝기 1단계 (플래시 LED가 매우 밝아서 낮게 시작)
    bool led_on_ = false;    // 지금 LED가 켜져 있는지
    rclcpp::Time last_;
    int frames_ = 0;
    int show_width_ = 480;
    double fps_ = 0.0;
};

int main(int argc, char * argv[])
{
    rclcpp::init(argc, argv);
    auto node = std::make_shared<RcCarPub>();

    // ROS 처리(사진 받기)는 별도 스레드에서 계속 돌림. 창도 이 스레드에서 만들었으니 여기서 닫음
    std::thread spin_thread([node]() {
        rclcpp::spin(node);
        cv::destroyAllWindows();
    });

    std::cout << "===== ESP32 RC카 조종 =====" << std::endl;
    std::cout << "[모터] f: 전진, b: 후진, l: 좌회전, r: 우회전, s: 정지, m 숫자: 속도 (예: m 5, 1~10단계)" << std::endl;
    std::cout << "[LED ] o: 켜기, x: 끄기, L 숫자: 밝기 (예: L 3, 1~10단계, 대문자 L)" << std::endl;
    std::cout << "[종료] q" << std::endl;

    char key;
    int n;
    while (rclcpp::ok() && std::cin >> key)
    {
        if (key == 'q') break;
        else if (key == 'f' || key == 'b' || key == 'l' || key == 'r' || key == 's') node->send_motor(key);
        else if (key == 'm' && std::cin >> n) node->set_speed(n);       // m 다음 숫자 = 모터 속도
        else if (key == 'o' || key == 'x') node->send_led(key);
        else if (key == 'L' && std::cin >> n) node->set_led_level(n);   // L 다음 숫자 = LED 밝기
        else {
            std::cin.clear();                                           // 숫자 자리에 글자가 오면 입력 초기화
            std::cin.ignore(1000, '\n');                               // 그 줄의 남은 글자 버리기
            std::cout << "f b l r s, m 숫자 (모터), o x, L 숫자 (LED), q (종료) 중 하나를 입력하세요." << std::endl;
        }
    }

    node->stop_all();        // 종료 전에 차 멈추고 LED 끄기
    rclcpp::shutdown();
    spin_thread.join();
    return 0;
}
```
</details>

| 기능 | `rc_car_sub.cpp` (ESP32) 줄 | `rc_car_pub.cpp` (PC) 줄 |
|---|---|---|
| 공통 (연결 · 노드 · 실행기) | 14–18, 26–29, 73–83, 197–235, 243–279, 281–323 | 10–35, 133–169 |
| 모터 | 19, 32–40, 92–125, 203–204, 219, 247–251, 285–288 | 11, 26, 38–57, 124, 154–155 |
| LED | 20, 43–47, 128–139, 205–206, 220, 254–256 | 12, 27, 61–81, 125–126, 156–157 |
| 카메라 | 21–22, 50–70, 142–194, 208–214, 221, 263–271 | 13–14, 29–33, 92–119, 139–142 |

---

## 9. 실행 방법 + 확인 명령어

처음 설치는 **[docs/SETUP.md](docs/SETUP.md)** 를 순서대로 따라 하세요. 설치가 끝났다면 실행은 터미널 2개면 됩니다.

```bash
# 터미널 1: Agent (계속 켜 두기)
~/microros_ws/start_agent.sh          # → RC카 전원을 켜면 'session established'

# 터미널 2: PC 노드
source /opt/ros/jazzy/setup.bash
source ~/ros2_ws/install/setup.bash
ros2 run rc_car rc_car_pub            # 창이 뜨고 실시간 화면이 나옴
```

| 입력 (Enter) | 동작 |
|---|---|
| `f` `b` `l` `r` `s` | 전진 · 후진 · 좌회전 · 우회전 · 정지 (2초 뒤 자동 정지) |
| `m 숫자` | 모터 속도 1~10 (처음 3) |
| `o` `x` | LED 켜기 · 끄기 |
| `L 숫자` | LED 밝기 1~10 (처음 1, 대문자 L) |
| `q` | 종료 (차 멈추고 LED 끄기) |

**확인 명령어** (mirrored 모드에서는 `ros2` 데몬이 멈출 수 있어 `--no-daemon`을 붙입니다)

```bash
ros2 node list --no-daemon --spin-time 3                       # /rc_car_pub, /rc_car_sub 가 보이면 연결 OK
ros2 topic list --no-daemon --spin-time 3                      # 토픽 3개
ros2 topic info /rc_car/cmd_vel -v --no-daemon --spin-time 3   # Publisher count: 1, Subscription count: 1
ros2 topic hz /rc_car/image/compressed --window 30             # 약 10Hz
ros2 topic echo /rc_car/led --no-daemon --spin-time 3          # LED 명령 보기
```

- `--spin-time 3`: 노드를 찾는 시간을 3초 줌. ESP32 노드는 Agent를 거쳐 알려지므로 기본(짧은 시간)으로는 가끔 안 보임.
- `topic info -v`에서 **Publisher / Subscription count가 둘 다 1**이면 PC와 RC카가 그 토픽으로 연결된 것.

---

## 10. 전체 동작 영상

https://github.com/2201052choijaemin/ROS_PROJECT/raw/main/RC_CAR/media/full_demo.mp4

<!-- ▲ GitHub 웹 편집기에서 media/full_demo.mp4 를 끌어다 놓으면 여기서 바로 재생됩니다 -->

| 기능별 동작 (원본) | | |
|---|---|---|
| <img src="media/motor_functions.gif" width="100%"><br>모터: f · b · l · r | <img src="media/led_functions.gif" width="100%"><br>LED: o · L 3 · L 1 · x | <img src="media/camera_live.gif" width="100%"><br>실시간 화면 10Hz |

---

## 11. 앞으로 할 것

지금 구조는 **토픽만 구독/발행하면 새 기능을 붙일 수 있게** 되어 있습니다. RC카 펌웨어는 그대로 두고, PC에 노드만 추가하면 됩니다.

| 순서 | 기능 | 방법 | 쓰는 토픽 |
|---|---|---|---|
| 1 | **사람 · 물체 인식** | PC에서 YOLO 노드가 사진을 구독 → 상자 그려서 표시 (사람 인식은 시험 완료) | 구독 `image/compressed` |
| 2 | **사람 따라가기** | 인식한 사람 상자의 **가로 위치**로 좌/우 회전, **크기**로 전진/정지 | 구독 image → 발행 `cmd_vel` |
| 3 | **라인(레일) 따라가기** | OpenCV로 바닥 선을 찾아 선의 중심이 화면 가운데 오도록 회전 | 구독 image → 발행 `cmd_vel` |
| 4 | **장애물 앞에서 멈추기** | 거리 센서(ToF) 추가 → 가까우면 정지 | 새 토픽 `/rc_car/range` |
| 5 | **직진 보정 자동화** | 바퀴 **엔코더**로 실제 회전수를 재서 좌우 PWM을 자동 보정 (지금은 0.93 고정값) | |
| 6 | **자율주행** | 위 1~5를 합쳐 목적지까지 스스로 이동 | |

**시간이 되면 할 것:** 키보드 대신 **조이스틱/게임패드**(`teleop_twist_joy`) · 화면 위에 속도/LED 상태 표시 · 배터리 전압 토픽 · 해상도/fps를 PC에서 바꾸는 파라미터.

---

## 12. 폴더 구성 + 따라 하기

```
RC_CAR/
├── README.md                ← 지금 이 문서
├── docs/
│   ├── SETUP.md             ← 처음부터 설치 · 빌드 · 업로드 따라 하기
│   └── CAMERA_HZ.md         ← 카메라 Hz 측정 자세히
├── src/rc_car/              ← ROS 2 패키지 (~/ros2_ws/src/ 에 복사)
│   ├── CMakeLists.txt       ← PC 노드 rc_car_pub 빌드
│   ├── package.xml
│   └── src/
│       ├── rc_car_pub.cpp   ← PC 노드 (colcon build)
│       ├── rc_car_sub.cpp   ← RC카 노드 (arduino-cli → ESP32)
│       └── rc_car_sub.ino   ← Arduino 빌드용 빈 파일 (이름 맞추기)
├── scripts/
│   ├── start_agent.sh       ← micro-ROS Agent 실행
│   └── ota_upload.sh        ← ESP32 컴파일 + 무선 업로드
├── images/                  ← 블럭도 · 코드 그림 · 그래프
└── media/                   ← 동작 GIF · 전체 영상
```

> ⚠️ `rc_car_sub.cpp`의 `YOUR_WIFI_NAME`, `YOUR_WIFI_PASSWORD`, `YOUR_OTA_PASSWORD`, `agent_ip`는 **자기 환경에 맞게** 바꿔야 합니다 (공개 저장소라 실제 값은 지웠습니다).

**다음 단계 → [docs/SETUP.md](docs/SETUP.md)**
