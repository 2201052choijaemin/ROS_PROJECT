# 🚗 ESP32-CAM RC카 — ROS 2로 PC에서 무선 조종하기

**PC 키보드로 RC카를 조종하고, RC카 카메라 화면을 PC에서 실시간으로 보는 프로젝트**입니다.
PC와 RC카(ESP32-CAM)가 둘 다 **ROS 2 노드**가 되어, Wi-Fi로 **토픽**을 주고받습니다.

| 🚗 모터 | 💡 LED | 📷 카메라 실시간 화면 |
|:---:|:---:|:---:|
| <img src="media/motor_functions.gif" width="100%"> | <img src="media/led_functions.gif" width="100%"> | <img src="media/camera_live.gif" width="100%"> |
| 이동 `f` `b` `l` `r` `s`<br>속도 `m 숫자` | 켜기 `o` · 끄기 `x`<br>밝기 `L 숫자` | RC카 카메라가 보는 장면이<br>PC 창에 바로 나옴 (1초에 10장) |

**이 프로젝트의 핵심**

- 🔧 **보드에서 하드웨어를 직접 코드로 제어** — 리눅스가 없는 작은 칩(ESP32) 안에서 ROS 노드가 돌면서 모터 · LED · 카메라 핀을 직접 다룹니다.
- 🔁 **양방향 ROS 통신** — 명령은 PC → RC카, 카메라 사진은 RC카 → PC. 모두 ROS 2 토픽입니다.
- 📏 **측정하고 고치기** — 카메라 화면이 들쭉날쭉한 문제를 `ros2 topic hz`로 재고, 원인을 찾아 1초 10장으로 일정하게 만들었습니다.

## 📑 목차

1. [전체 구성](#1-전체-구성)
2. [하드웨어](#2-하드웨어)
3. [통신 방법](#3-통신-방법)
4. [기능별 구현](#4-기능별-구현) — 모터 · LED · 카메라 실시간 화면
5. [최종 시연 영상](#5-최종-시연-영상)
6. [개발하며 해결한 문제](#6-개발하며-해결한-문제)
7. [남은 문제](#7-남은-문제)
8. [앞으로의 계획](#8-앞으로의-계획)
9. [개발 환경 · 폴더 구성 · 실행 방법](#9-개발-환경--폴더-구성--실행-방법)

---

## 1. 전체 구성

<p align="center"><img src="media/overall_block_v7.gif" width="100%"></p>

1. PC에서 키를 누르면 → PC 노드 `rc_car_pub`이 **명령**을 보낸다.
2. 명령이 **Wi-Fi**를 타고 RC카로 간다 → RC카 노드 `rc_car_sub`가 받아서 **바퀴를 돌리거나 LED를 켠다.**
3. 반대로 RC카 카메라는 사진을 계속 찍어 **PC로 보내고** → PC 창에 화면이 나온다.

| | PC | RC카 (ESP32-CAM) |
|---|---|---|
| **노드** | `rc_car_pub` | `rc_car_sub` |
| **보내는 것** | 모터 명령, LED 명령 | 카메라 사진 |
| **받는 것** | 카메라 사진 | 모터 명령, LED 명령 |

---

## 2. 하드웨어

<p align="center"><img src="images/01_kit_parts.png" width="70%"></p>
<p align="center"><sub>키트 구성품 (출처: 아이씨뱅큐 「ESP32 카메라 RC카」)</sub></p>

<table>
<tr><th>부품</th><th>역할</th><th>설명</th></tr>
<tr><td align="center"><b>ESP32-CAM 개발보드</b><br><img src="images/parts/esp32cam.png" width="110"></td><td><b>RC카의 두뇌</b></td><td>PC에서 온 명령으로 모터 · LED를 움직이고, 카메라로 찍은 사진을 Wi-Fi로 PC에 보낸다<br>사양 : 240MHz · 메모리 520KB · Wi-Fi 2.4GHz · 카메라 OV3660 (300만 화소)</td></tr>
<tr><td align="center"><b>ESP32-CAM 확장보드</b><br><img src="images/parts/shield.png" width="110"></td><td><b>PC ↔ ESP32 중계</b></td><td>PC의 USB 신호를 ESP32가 알아듣는 신호(시리얼)로 바꿔 코드를 넣어 준다. 차에서는 ESP32-CAM을 꽂아 세우는 받침대 + 점퍼선을 꽂는 자리</td></tr>
<tr><td align="center"><b>L298N 모터 드라이버</b><br><img src="images/parts/l298n.png" width="110"></td><td><b>모터에 힘을 주는 장치</b></td><td>ESP32의 약한 신호를 받아 배터리 전기로 모터를 돌린다. ESP32에도 5V 전원을 준다</td></tr>
<tr><td align="center"><b>DC 모터 (2개)</b><br><img src="images/parts/motor.png" width="110"></td><td><b>바퀴를 돌리는 힘</b></td><td>왼쪽 · 오른쪽 바퀴를 따로 돌려서 앞 · 뒤 · 좌 · 우로 움직인다</td></tr>
<tr><td align="center"><b>배터리 홀더</b><br><img src="images/parts/battery.png" width="110"></td><td><b>전원</b></td><td>18650 배터리 2개 (7.4V). 모터와 ESP32에 전기를 준다</td></tr>
<tr><td align="center"><b>안테나</b><br><img src="images/parts/antenna.png" width="45"></td><td><b>Wi-Fi 신호 강화</b></td><td>Wi-Fi 신호를 더 잘 잡아서 영상이 끊기지 않게 한다</td></tr>
</table>

<details>
<summary><b>📷 실제로 조립한 RC카 보기</b></summary>
<p align="center"><img src="images/02_car_parts.png" width="100%"></p>
</details>

**배선**

<p align="center"><img src="images/03_wiring.png" width="100%"></p>

ESP32-CAM은 **확장보드에 꽂혀 있고**, 점퍼선은 확장보드의 핀(보드에 `IO14` 처럼 적힌 곳)에 꽂습니다.
직접 연결하는 선은 **모터 신호 4개 + 전원 2개**뿐입니다.

| 선 색 (그림) | ESP32-CAM 쪽 | → | L298N 쪽 | 하는 일 |
|---|---|:---:|---|---|
| 🟨 노랑 | **IO14** | → | IN1 | 오른쪽 모터 (L298N OUT1 · OUT2) |
| 🟦 파랑 | **IO15** | → | IN2 | 〃 |
| 🟩 초록 | **IO13** | → | IN3 | 왼쪽 모터 (L298N OUT3 · OUT4) |
| 🟧 주황 | **IO12** | → | IN4 | 〃 |
| 🟥 빨강 | **5V** | ← | +5V | ESP32 전원 (L298N이 만들어 줌) |
| ⬛ 검정 | **GND** | ↔ | GND | 공통 접지 |

| 그 밖의 연결 | |
|---|---|
| 배터리 + / − | L298N **VDD / GND** 단자 (모터와 ESP32 전원 모두 여기서) |
| 플래시 LED (**IO4**) · 카메라 | ESP32-CAM 보드에 **이미 붙어 있어서** 선이 필요 없음 |

> 카메라가 핀을 많이 써서, 남는 핀 **12 · 13 · 14 · 15**를 모터에 썼습니다.

---

## 3. 통신 방법

PC와 RC카는 **토픽 3개**로만 대화합니다.

| 토픽 | 방향 | 메시지 타입 | 내용 |
|---|---|---|---|
| `/rc_car/cmd_vel` | PC → RC카 | `geometry_msgs/Twist` | 앞뒤(`linear.x`) · 회전(`angular.z`), 크기 = 속도 단계 |
| `/rc_car/led` | PC → RC카 | `std_msgs/Int32` | LED 밝기 단계 (0 = 끔, 1~10) |
| `/rc_car/image/compressed` | RC카 → PC | `sensor_msgs/CompressedImage` | JPEG 사진 (800×600, 1초에 10장) |

**통신 경로**

<p align="center"><img src="images/comm_path.png" width="100%"></p>

**통신에 사용한 것**

| 사용한 것 | 하는 일 | 쓴 이유 |
|---|---|---|
| **micro-ROS** | ESP32 안에서 ROS 노드를 돌림 | ESP32는 메모리(520KB)가 작아 보통 ROS 2를 못 돌림. 작은 칩용 ROS인 micro-ROS로 **보드 안에서 직접 토픽을 주고받음** |
| **micro-ROS Agent** | PC에서 도는 **통역 프로그램** (노드 아님) | ESP32의 가벼운 통신(XRCE-DDS)을 ROS 2 통신(DDS)으로 바꿔 줘야 PC 노드와 대화할 수 있음 |
| **Wi-Fi (2.4GHz 공유기)** | PC와 RC카를 선 없이 연결 | 차가 움직여야 하므로 무선. ESP32는 **2.4GHz만** 지원 |
| **UDP 8888번 포트** | Agent ⇄ ESP32 메시지 통로 | micro-ROS의 Wi-Fi 기본 방식. 연결 절차가 가벼워 빠름 (빠진 조각은 micro-ROS가 다시 보내 줌) |
| **QoS reliable** | 빠진 조각이 있으면 다시 보냄 | 사진(약 30KB)은 조각으로 나눠 보내야 하는데, 조각 나누기는 reliable에서만 됨 → 3분 동안 **사진 0장 손실** |
| **WSL2 mirrored 모드** | WSL(리눅스)이 Windows와 **같은 IP**를 씀 | 기본 모드에서는 WSL이 PC 안쪽 가상 주소(172.x)라 ESP32가 Agent를 찾을 수 없음 |
| **OTA (무선 업로드)** | Wi-Fi로 ESP32에 코드 올리기 | 돌아다니는 차에 매번 USB를 꽂을 수 없음. 처음 1번만 USB |

**안전장치** : ESP32가 1초마다 Agent에 연결 확인(ping)을 보내고, **3번 연속 실패**하면 모터를 멈추고 LED를 끈 뒤 다시 연결을 기다립니다.

---

## 4. 기능별 구현

> 기능은 하나씩 따로 만들고 마지막에 노드 2개(`rc_car_pub`, `rc_car_sub`)로 합쳤습니다. 그래서 아래 블럭도의 노드 이름은 기능별 이름(`motor_pub`, `led_sub` …)입니다.

### 4-1. 🚗 모터

<p align="center"><img src="images/block_motor.png" width="100%"></p>

| 키 | 보내는 값 | 결과 |
|---|---|---|
| `f` / `b` | `linear.x = +속도 / −속도` | 전진 / 후진 |
| `l` / `r` | `angular.z = +속도 / −속도` | 제자리 좌회전 / 우회전 |
| `s` | 모두 0 | 정지 |
| `m 숫자` | (보내지 않음) | 다음 명령의 속도 단계 1~10 |

- **방향** = L298N 입력 핀 2개 중 **어느 쪽에 신호를 주느냐**로 정합니다.
- **속도** = PWM(전기를 빠르게 켰다 껐다 하는 방법) 세기. **단계 × 25.5** (10단계 = 최대 255). 처음은 3단계.
- **2초 뒤 자동 정지** — 명령이 끊겨도 계속 달리지 않게 하는 안전장치.
- 오른쪽 모터가 조금 더 세서 **오른쪽만 0.93배**로 줄여 똑바로 가게 맞췄습니다.

<details>
<summary><b>📄 모터 코드 보기</b></summary>

**RC카 쪽 (`rc_car_sub.cpp`)**

<p align="center"><img src="images/code_motor_sub.png" width="100%"></p>

**PC 쪽 (`rc_car_pub.cpp`)**

<p align="center"><img src="images/code_motor_pub.png" width="100%"></p>

</details>

### 4-2. 💡 LED

<p align="center"><img src="media/block_led.gif" width="100%"></p>

| 키 | 보내는 값 | 결과 |
|---|---|---|
| `o` | 지금 단계 (처음 1) | 켜기 |
| `x` | 0 | 끄기 |
| `L 숫자` | 1~10 | 밝기 바꾸기 (켜져 있을 때 바로 적용) |

- ESP32의 **GPIO 4번 플래시 LED**를 PWM으로 밝기 조절 (단계 × 25.5).
- PWM을 **20kHz**로 설정 — 낮은 주파수에서는 LED 회로에서 삐 소리가 났습니다.
- 처음 밝기는 1단계 — 플래시가 매우 밝아서 눈부심을 막기 위해.

<details>
<summary><b>📄 LED 코드 보기</b></summary>

**RC카 쪽 (`rc_car_sub.cpp`)**

<p align="center"><img src="images/code_led_sub.png" width="100%"></p>

**PC 쪽 (`rc_car_pub.cpp`)**

<p align="center"><img src="images/code_led_pub.png" width="100%"></p>

</details>

### 4-3. 📷 카메라 실시간 화면

<p align="center"><img src="media/block_camera.gif" width="100%"></p>

RC카 앞에 달린 카메라가 찍은 장면을 **PC 창에 실시간으로** 보여 줍니다.
모터·LED와 **반대 방향**입니다: RC카가 사진을 **보내고(발행)**, PC가 **받아서(구독)** 창에 띄웁니다.

| 실시간 화면 (PC 창) | `ros2 topic hz` (같은 시간) |
|---|---|
| <img src="media/camera_live.gif" width="100%"> | <img src="media/camera_hz.gif" width="100%"> |

**개선 — "빠르지만 들쭉날쭉" → "1초에 10장으로 일정하게"**

처음에는 사진을 쉬지 않고 계속 보내서 1초에 **8 ~ 21장**으로 들쭉날쭉했고, 화면이 멈췄다 빨라졌다 했습니다.
**타이머로 0.1초마다 1장**씩 보내고, 한 번에 보내는 조각 크기를 키워(512B → 1.4KB) **일정하게** 만들었습니다.

| 60초 동안 측정 | 1초에 받은 사진 수 (평균) | 1초에 받은 사진 수 (범위) | 사진 사이 간격이 흔들린 정도 |
|---|---|---|---|
| 처음 코드 | 13.9 Hz | 8 ~ 21장 | 55.9 ms |
| **최종 코드** | **10.3 Hz** | **9 ~ 12장** | **23.2 ms** |

→ 평균은 일부러 조금 낮추고, 흔들림을 **절반 이하**로 줄였습니다. 자세한 측정: [docs/CAMERA_HZ.md](docs/CAMERA_HZ.md)

<details>
<summary><b>📄 카메라 코드 보기</b></summary>

**RC카 쪽 (`rc_car_sub.cpp`)**

<p align="center"><img src="images/code_cam_sub.png" width="100%"></p>

**PC 쪽 (`rc_car_pub.cpp`)**

<p align="center"><img src="images/code_cam_pub.png" width="100%"></p>

</details>

---

## 5. 최종 시연 영상

모터 → LED → 카메라 실시간 화면을 차례로 실행한 영상입니다 (52초, 소리 없음).

https://github.com/user-attachments/assets/a8bcaeb4-0690-4373-89fd-e8d65dec5532

### 전체 코드

모터 · LED · 카메라를 하나로 합친 **최종 코드**입니다. 같은 색 = 같은 일, 번호 = 오른쪽 설명.

- RC카(ESP32) 노드: [src/rc_car/src/rc_car_sub.cpp](src/rc_car/src/rc_car_sub.cpp) — 모터 + LED + 카메라
- PC 노드: [src/rc_car/src/rc_car_pub.cpp](src/rc_car/src/rc_car_pub.cpp) — 키보드 조종 + 화면

<details>
<summary><b>📄 RC카 쪽 전체 코드 보기 (<code>rc_car_sub.cpp</code>, 323줄)</b></summary>

<p align="center"><img src="images/full_sub_1.png" width="100%"></p>
<p align="center"><img src="images/full_sub_2.png" width="100%"></p>

</details>

<details>
<summary><b>📄 PC 쪽 전체 코드 보기 (<code>rc_car_pub.cpp</code>, 169줄)</b></summary>

<p align="center"><img src="images/full_pub.png" width="100%"></p>

</details>

---

## 6. 개발하며 해결한 문제

| 문제 | 원인 | 해결 |
|---|---|---|
| ESP32가 PC의 Agent를 못 찾음 | WSL 기본 모드는 PC 안쪽 가상 주소(172.x)를 씀 | **WSL2 mirrored 모드**로 WSL이 PC와 같은 IP를 쓰게 함 |
| 카메라 화면이 멈췄다 빨라졌다 함 (1초 8~21장) | 쉬지 않고 계속 보냄 + 조각이 작아(512B) 오가는 횟수가 많음 | **10Hz 타이머** + micro-ROS 라이브러리를 **조각 1.4KB**로 다시 빌드 → 9~12장으로 일정 |
| 연결 확인(ping)할 때마다 사진이 잠깐 멈춤 | 확인할 때 최대 0.3초 동안 다른 일을 못 함 | 기다리는 시간을 **50ms × 1번**으로 줄이고, 3번 연속 실패할 때만 끊김으로 판단 |
| Enter를 기다리는 동안 화면이 안 나옴 | 키보드 입력(`cin`)이 Enter까지 프로그램을 멈춤 | 사진 받기를 **별도 스레드**에서 돌림 |
| LED를 켜면 삐— 소리가 남 | PWM 1kHz는 사람 귀에 들리는 주파수 | LED PWM을 **20kHz**로 (사람이 못 듣는 영역) |
| 카메라 · 모터 · LED가 모두 PWM을 씀 | 같은 PWM 채널을 쓰면 서로 설정을 덮어씀 | 카메라 0번, LED는 멀리 떨어진 **7번 채널**로 따로 |
| 직진하면 한쪽으로 휨 | 같은 PWM에도 오른쪽 모터가 조금 더 셈 | 직접 달려 보며 찾은 값으로 **오른쪽 × 0.93** |
| 카메라 화면이 거꾸로 나옴 | 카메라가 차에 뒤집혀 달려 있음 | 카메라 설정에서 **위아래 뒤집기** (`vflip`) |

---

## 7. 남은 문제

| 문제 | 지금 상태 | 해결 방법 (생각한 것) |
|---|---|---|
| 1단계 속도에서는 차가 안 움직임 | PWM 25(10%)로는 모터 마찰을 못 이겨서 **2단계부터** 움직임 | 단계와 PWM 대응을 바꾸기 (1단계 = 움직이기 시작하는 최소 PWM) |
| 속도에 따라 차가 조금 휨 | 좌우 모터 힘 차이를 **3단계 기준**으로만 맞춤 (오른쪽 × 0.93) | 바퀴 회전수를 재는 **엔코더**로 좌우 속도를 맞추기 |
| 키 입력 방식 | 코드를 읽기 쉽게 하려고 **키 + Enter** 방식을 골랐음. 대신 키 1번 = 2초 이동이라 부드럽게 조종하기는 어려움 | 키를 누르고 있는 동안 계속 움직이는 방식으로 바꾸기 |
| 화면이 가끔 잠깐 멈춤 | Wi-Fi 간섭으로 조각을 다시 보낼 때 늦게 옴 (3분 중 0.45초 1번) | 공유기 가까이 · 채널 바꾸기, 사진 크기 줄이기 |
| 화질 · 속도 한계 | ESP32 Wi-Fi가 보낼 수 있는 양 때문에 **800×600, 1초 10장**이 한계 | 목적에 맞게 해상도와 속도 중 고르기 (예: 인식용은 크게 · 느리게, 조종용은 작게 · 빠르게) |
| PC IP가 코드에 고정 | PC IP가 바뀌면 ESP32 코드를 고쳐 다시 올려야 함 | 공유기에서 PC · RC카 **IP 고정** |

---

## 8. 앞으로의 계획

방향은 두 가지입니다.

- **보드(ESP32)에 센서를 더 달아 직접 제어하기** — 리눅스 보드로 바꾸지 않고, 지금처럼 핀과 신호를 코드로 직접 다룹니다. 급하게 멈춰야 하는 일은 PC를 거치지 않고 보드가 바로 처리합니다.
- **PC에 노드 붙이기** — 토픽으로 나눠 두었기 때문에, 기존 코드를 거의 안 고치고 노드를 하나 더 붙이면 됩니다.

| 계획 | 방법 |
|---|---|
| 🧍 **사람 · 물체 인식** | PC에 인식 노드(YOLO)를 하나 더 만들어 `/rc_car/image/compressed`를 구독 → 사람이 보이면 `/rc_car/cmd_vel`로 정지 명령 |
| 📏 **장애물 앞 자동 정지** | 거리 센서(ToF)를 ESP32에 달아서, PC를 거치지 않고 **보드에서 바로** 멈추기 (Wi-Fi가 끊겨도 동작) |
| ⚙️ **똑바로 달리기** | 엔코더로 좌우 바퀴 속도를 재서 자동으로 맞추기 |
| 📷 **더 넓게 보기** | 광각(160°) 카메라 모듈로 바꾸기 (같은 커넥터라 그대로 꽂힘) |
| 🚗 **자율주행** | 인식 결과를 보고 `/rc_car/cmd_vel`을 스스로 보내는 노드 (메시지 타입이 ROS 표준 `Twist`라 그대로 사용 가능) |

---

## 9. 개발 환경 · 폴더 구성 · 실행 방법

| | 사용한 것 |
|---|---|
| PC | Windows 11 + **WSL2 (Ubuntu 24.04, mirrored 모드)** |
| ROS | **ROS 2 Jazzy**, micro-ROS Agent (Jazzy) |
| RC카 | ESP32-CAM (AI Thinker), ESP32 Arduino 코어 2.0.17, micro_ros_arduino (Jazzy, MTU 1400으로 다시 빌드) |
| 언어 | C++ (PC 노드, ESP32 노드 모두) |

```
RC_CAR/
├── src/rc_car/src/
│   ├── rc_car_pub.cpp   ← PC 노드 (키보드 조종 + 화면)
│   └── rc_car_sub.cpp   ← RC카(ESP32) 노드 (모터 + LED + 카메라)
├── scripts/             ← Agent 실행, 무선 업로드(OTA) 스크립트
├── docs/                ← 설치 방법, 카메라 측정 기록
├── images/ · media/     ← README 그림 · GIF
```

**실행 (터미널 2개)**

```bash
~/microros_ws/start_agent.sh     # 1) Agent 켜기 → RC카 전원 ON
ros2 run rc_car rc_car_pub       # 2) PC 노드 실행 → 키 입력으로 조종
```

처음부터 설치하는 방법은 [docs/SETUP.md](docs/SETUP.md)에 있습니다.
