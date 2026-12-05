# 🚗 ESP32-CAM RC카 — ROS 2로 PC에서 무선 조종하기

**PC 키보드로 RC카를 조종하고, RC카 카메라 화면을 PC에서 실시간으로 보는 프로젝트**입니다.
PC와 RC카(ESP32-CAM)가 둘 다 **ROS 2 노드**가 되어, Wi-Fi로 **토픽**을 주고받습니다.

| 🚗 모터 | 💡 LED | 📷 카메라 실시간 화면 |
|:---:|:---:|:---:|
| <img src="media/motor_functions.gif" width="100%"> | <img src="media/led_functions.gif" width="100%"> | <img src="media/camera_live.gif" width="100%"> |
| 이동 `f` `b` `l` `r` `s`<br>속도 `m 숫자` | 켜기 `o` · 끄기 `x`<br>밝기 `L 숫자` | RC카 카메라가 보는 장면이<br>PC 창에 바로 나옴 (1초에 10장) |

## 📑 목차

1. [전체 구성](#1-전체-구성)
2. [하드웨어](#2-하드웨어)
3. [통신 방법](#3-통신-방법)
4. [기능별 구현](#4-기능별-구현) — 모터 · LED · 카메라 실시간 화면 (펼쳐서 보기)
5. [최종 시연 영상](#5-최종-시연-영상)
6. [폴더 구성 · 실행 방법](#6-폴더-구성--실행-방법)

---

## 1. 전체 구성

<p align="center"><img src="media/overall_block_v6.gif" width="100%"></p>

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

**어떻게 Wi-Fi로 ROS 메시지가 가나?**

- **micro-ROS** : ESP32는 메모리가 작아서 보통 ROS 2를 못 돌립니다. 작은 칩용 ROS인 micro-ROS를 써서 **ESP32 안에서 ROS 노드가 직접 돕니다.**
- **micro-ROS Agent** : PC에서 도는 **통역 프로그램** (노드 아님). ESP32의 가벼운 통신을 ROS 2 통신으로 바꿔 PC 노드와 이어 줍니다.
- **연결** : 같은 공유기 Wi-Fi, UDP 8888번 포트.
- **안전장치** : 연결이 끊기면 RC카가 스스로 **모터를 멈추고 LED를 끕니다.**

---

## 4. 기능별 구현

> 기능은 하나씩 따로 만들고 마지막에 노드 2개(`rc_car_pub`, `rc_car_sub`)로 합쳤습니다. 그래서 펼친 블럭도의 노드 이름은 기능별 이름(`motor_pub`, `led_sub` …)입니다.

제목을 누르면 기능별 블럭도 · 키 · 코드가 펼쳐집니다.

<details>
<summary><b>🚗 모터 — 키보드로 앞 · 뒤 · 좌 · 우 이동, 속도 조절 (펼치기)</b></summary>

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

</details>

<details>
<summary><b>💡 LED — 플래시 LED 켜기 · 끄기 · 밝기 조절 (펼치기)</b></summary>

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

**RC카 쪽**

<p align="center"><img src="images/code_led_sub.png" width="100%"></p>

**PC 쪽**

<p align="center"><img src="images/code_led_pub.png" width="100%"></p>

</details>

</details>

<details>
<summary><b>📷 카메라 실시간 화면 — RC카 카메라 장면을 PC 창에 보여 주기 (펼치기)</b></summary>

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

**RC카 쪽**

<p align="center"><img src="images/code_cam_sub.png" width="100%"></p>

**PC 쪽**

<p align="center"><img src="images/code_cam_pub.png" width="100%"></p>

</details>

</details>

---

## 5. 최종 시연 영상

모터 → LED → 카메라 실시간 화면을 차례로 실행한 영상입니다 (52초, 소리 없음).

https://github.com/2201052choijaemin/ROS_PROJECT/raw/main/RC_CAR/media/full_demo.mp4

<!-- ▲ 위 링크 줄을 지우고, GitHub 웹 편집기에서 media/full_demo.mp4 (Desktop\12_07_GIF\full_demo_1280.mp4) 를 이 자리에 끌어다 놓으면 README 안에서 바로 재생됩니다 -->

---

## 6. 폴더 구성 · 실행 방법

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
