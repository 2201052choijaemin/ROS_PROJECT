# 구현 2 (12/02): LED 밝기 조절 + 실시간 카메라 화면 (ROS 2 + micro-ROS)

<table align="center">
<tr>
<td align="center"><b>💡 LED: 켜기 · 끄기 · 밝기 올리기 · 밝기 내리기</b><br><img src="media/led_functions.gif" width="340" alt="LED 켜기, 끄기, 밝기 올리기, 밝기 내리기"></td>
<td align="center"><b>📷 실시간 카메라 화면</b><br><img src="media/camera_live.gif" width="400" alt="실시간 카메라 화면"></td>
</tr>
</table>

> **한 문장 소개**: RC카의 카메라가 찍은 사진을 **ROS 2 토픽**으로 PC에 계속 보내서, PC 창에 **실시간 화면**(1초에 약 16장)으로 띄웁니다. 같은 방식으로 PC에서 RC카의 **LED 밝기**도 조절합니다.
>
> **이번 구현의 범위**: [구현 1 (11/30)](../11_30/README.md)의 **모터**에 이어 **LED**와 **실시간 카메라 화면**을 추가했습니다. LED는 모터와 구조가 같아서 **간단히** 다루고, 새로운 내용이 많은 **실시간 화면**을 자세히 설명합니다.
>
> micro-ROS와 Agent가 무엇인지는 [구현 1의 2장](../11_30/README.md#2-micro-ros와-agent-무엇이고-왜-썼나)에 정리해 두었습니다.

---

## 목차

| 순서 | 내용 |
|---|---|
| [1. 무엇을 만들었나](#1-무엇을-만들었나) | 전체 그림, 모터·LED·카메라 메시지 비교 |
| [2. LED 밝기 조절 (간단히)](#2-led-밝기-조절-간단히) | 흐름, 실행 화면, 전체 코드 (펼치기) |
| [3. 실시간 카메라 화면](#3-실시간-카메라-화면) | 사진이 화면까지 가는 길, 실행 화면, 코드 |
| [4. 구현 결과](#4-구현-결과) | 결과 표 |
| [5. 문제점과 해결 과정](#5-문제점과-해결-과정) | 실제로 부딪힌 문제 |
| [6. 남은 문제점과 개선 계획](#6-남은-문제점과-개선-계획) | 앞으로 고칠 것 |
| [7. 폴더 구성](#7-폴더-구성) | 파일 위치 |

---

## 1. 무엇을 만들었나

![무엇을 만들었나](images/00_overview.png)

**쉽게 말하면**
- **LED**: PC의 **led_pub**이 밝기 단계(숫자 1개)를 토픽 `/rc_car/led`에 올리면, RC카 보드 안의 **led_sub**가 받아서 플래시 LED를 켭니다. **모터와 같은 방향(PC → RC카)**입니다.
- **실시간 화면**: 반대로 RC카 보드 안의 **camera_pub**이 사진을 토픽 `/rc_car/image/compressed`에 **쉬지 않고** 올리고, PC의 **camera_sub**가 받아서 창에 띄웁니다. 처음으로 **RC카가 보내고 PC가 받는(RC카 → PC)** 기능입니다.
- 두 기능 모두 PC와 RC카 사이는 **Wi-Fi**이고, **micro-ROS Agent**가 통역을 맡습니다. 구현 1과 같습니다.

| 항목 | 💡 LED | 📷 실시간 화면 |
|---|---|---|
| 보내는 쪽 (발행) | PC: `led_pub` (C++) | RC카: `camera_pub` (C, micro-ROS) |
| 받는 쪽 (구독) | RC카: `led_sub` (C, micro-ROS) | PC: `camera_sub` (C++) |
| 토픽 | `/rc_car/led` | `/rc_car/image/compressed` |
| 메시지 타입 | `std_msgs/msg/Int32` (정수 1개, 4바이트) | `sensor_msgs/msg/CompressedImage` (JPEG 사진, 약 30KB) |
| 보내는 때 | 키를 누를 때만 | **계속** (1초에 약 16장) |
| 결과 | 플래시 LED 밝기 10단계 | PC 창에 800×600 실시간 화면 |

---

## 2. LED 밝기 조절 (간단히)

![LED 통신 블럭도](media/led_block.gif)

**그림 읽는 법**: 왼쪽(PC)에서 오른쪽(LED)으로 따라가면 됩니다. 마지막 ⑦ 칸은 **실제 LED 영상**입니다.

- 구조는 **모터와 똑같습니다.** 다른 점은 메시지가 Twist(실수 6개)가 아니라 **Int32(정수 1개)**라는 것뿐입니다.
- 키 `o`(켜기), `x`(끄기), `+`/`−`(밝기 1~10단계)를 누르면 **단계 숫자**를 보내고, RC카는 **숫자 × 25.5**를 PWM 세기로 씁니다.
- Agent와 연결이 끊기면 RC카가 **LED를 스스로 끕니다.**

**LED 기능은 4가지입니다**

| 기능 | 키 | 보내는 값 (`data`) | RC카에서 일어나는 일 |
|---|:---:|---|---|
| 💡 **켜기** | `o` | 지금 단계 (처음 1) | 그 단계 밝기로 켜짐 (1단계 = PWM 25) |
| ⚫ **끄기** | `x` | 0 | 바로 꺼짐 |
| 🔆 **밝기 올리기** | `+` | 한 단계 위 (최대 10) | 한 번 누를 때마다 한 단계씩 밝아짐 |
| 🔅 **밝기 내리기** | `−` | 한 단계 아래 (최소 1) | 한 번 누를 때마다 한 단계씩 어두워짐 |

**실제 동작** (한 영상에 4가지 기능이 순서대로 나옵니다. 위 막대는 누른 키, 아래 막대는 지금 쓰는 기능)

<p align="center"><img src="media/led_functions.gif" width="400" alt="LED 켜기, 끄기, 밝기 올리기, 밝기 내리기"></p>

켜기 → 끄기 → 다시 켜기 → 밝기 올리기(2번) → 밝기 내리기(2번) → 끄기 순서입니다.

> 휴대폰 카메라가 밝기를 자동으로 맞추기 때문에, 영상에서는 실제 눈으로 볼 때보다 밝기 차이가 작게 보입니다.

**직접 실행한 화면**

![LED 실행 화면](images/02_led_screens.png)

<details>
<summary><b>💬 PC와 RC카는 어떻게 대화하나: LED 편 (펼치기)</b></summary>

<br>

모터와 같은 **택배** 비유입니다. 상자만 작아졌습니다.

| 택배 | ROS 2 | LED | (참고) 모터 |
|---|---|---|---|
| 상자 모양 | 메시지 타입 | `std_msgs/msg/Int32` (`data` 칸 1개) | `geometry_msgs/msg/Twist` (칸 6개) |
| 보내는 사람 / 받는 사람 | 노드 | `led_pub` (PC) / `led_sub` (RC카) | `motor_pub` / `motor_sub` |
| 주소 | 토픽 | `/rc_car/led` | `/rc_car/cmd_vel` |
| 보내기 / 도착 알림 | `publish()` / 콜백 | `mypub->publish()` / `led_callback()` | `mypub->publish()` / `cmd_callback()` |
| 상자 가져오기 (include) | 헤더 | PC `std_msgs/msg/int32.hpp`, RC카 `std_msgs/msg/int32.h` | `twist.hpp` / `twist.h` |
| 빌드 설정 (CMakeLists) | 패키지 연결 | `find_package(std_msgs)`, `ament_target_dependencies(led_pub rclcpp std_msgs)` | `geometry_msgs` |

코드에서 바뀐 것은 **타입 이름과 토픽 이름**뿐이고, 노드·발행·구독·콜백 구조는 모터 코드와 같습니다.

</details>

<details>
<summary><b>📄 led_pub.cpp 전체 코드 + 통신 부분 표시 (PC, 48줄) (펼치기)</b></summary>

<br>

![led_pub.cpp 전체 코드](images/03_code_led_pub.png)

| 번호 | 줄 | 통신에서 하는 일 |
|:---:|:---:|---|
| ① | 4–5 | `rclcpp`와 **Int32 타입**(`int32.hpp`) 가져오기 |
| ② | 11–12 | ROS 2 시작, 노드 **led_pub** 생성 |
| ③ | 13 | QoS 설정 (최근 10개 보관) |
| ④ | 14–15 | **Publisher 생성**: 토픽 `/rc_car/led`, 타입 Int32 |
| ⑤ | 24, 35, 37–38 | 보낼 숫자 `data` 채우기 (밝기 단계 또는 0) |
| ⑥ | 26, 43 | **`publish()`로 발행** |
| ⑦ | 46 | ROS 2 종료 |

파일로 보기: [`src/rc_car/src/led_pub.cpp`](src/rc_car/src/led_pub.cpp)

</details>

<details>
<summary><b>📄 led_sub.cpp 전체 코드 + 통신 부분 표시 (RC카 보드, 126줄) (펼치기)</b></summary>

<br>

![led_sub.cpp 전체 코드](images/03_code_led_sub.png)

| 번호 | 줄 | 통신에서 하는 일 |
|:---:|:---:|---|
| ① | 10–15 | micro-ROS 라이브러리와 **같은 Int32 타입**(`int32.h`) 가져오기 |
| ② | 18–22 | Wi-Fi와 Agent(PC) 주소, UDP 8888 |
| ③ | 33–38 | 통신 객체 선언: support, node, subscription, executor, 받은 값을 담을 `led_msg` |
| ④ | 51–53 | `led_callback()`: 도착한 데이터를 Int32로 읽어 `m->data`(밝기 단계) 사용 |
| ⑤ | 61–71 | **노드 led_sub + Subscriber 생성**, 메시지가 오면 콜백 실행하도록 등록 |
| ⑥ | 73–80 | 연결이 끊기면 통신 객체 정리 |
| ⑦ | 88 | **`set_microros_wifi_transports()`**: Wi-Fi로 Agent와 연결 |
| ⑧ | 101–125 | ping으로 연결 관리, **`spin_some()`으로 새 메시지 확인**, 끊기면 LED 끄기 |

파일로 보기: [`src/rc_car/src/led_sub.cpp`](src/rc_car/src/led_sub.cpp)

</details>

<details>
<summary><b>📄 CMakeLists.txt: LED에 필요한 설정 (펼치기)</b></summary>

<br>

![CMakeLists.txt LED 부분](images/03_code_cmake_led.png)

| 번호 | 줄 | 하는 일 |
|:---:|:---:|---|
| ① | 9–10 | `rclcpp`와 **`std_msgs`**(Int32 타입이 든 패키지) 찾기 |
| ② | 16–17 | `led_pub` 실행 파일을 만들고 두 패키지 연결 → 코드에서 `int32.hpp`를 쓸 수 있음 |
| ③ | 23–24, 26–27 | `ros2 run rc_car led_pub`으로 실행할 수 있게 설치 |

`led_sub`는 ESP32용이라 여기서 빌드하지 않고 arduino-cli로 빌드합니다.

</details>

<details>
<summary><b>직접 따라 해 보려면: LED 실행 명령어 (펼치기)</b></summary>

```bash
# ① RC카에 LED 프로그램 올리기 (Wi-Fi 무선 업로드)
~/microros_ws/ota/ota_upload.sh ~/ros2_ws/src/rc_car/src/led_sub.cpp

# ② 터미널 1: Agent (계속 켜 둠)
~/microros_ws/start_agent.sh          # 이 폴더의 scripts/start_agent.sh

# ③ 터미널 2: LED 조종
source ~/ros2_ws/install/setup.bash
ros2 run rc_car led_pub
#   o 켜기 · x 끄기 · + / − 밝기 · q 끄고 종료  (누른 뒤 Enter)

# ④ 터미널 3: 연결 확인
source /opt/ros/jazzy/setup.bash
ros2 node list --no-daemon --spin-time 3                 # /led_pub, /led_sub
ros2 topic info /rc_car/led --no-daemon --spin-time 3    # Publisher 1, Subscription 1
ros2 topic echo /rc_car/led --no-daemon                  # 키를 누를 때마다 data: 숫자
```

</details>

---

## 3. 실시간 카메라 화면

<table>
<tr>
<td width="55%">

**RC카 카메라 화면이 PC 창에 실시간으로 나옵니다** 📷

- 손을 흔들거나 물건을 들이밀면 **바로** 화면에 보입니다.
- 창 왼쪽 위의 초록 글자는 **1초에 받은 사진 수(fps)**와 **사진 크기(800×600)**입니다.
- 사진은 HTTP나 웹 서버가 아니라 **ROS 2 토픽(micro-ROS)**으로만 전달됩니다.

</td>
<td width="45%" align="center"><img src="media/camera_live.gif" width="300" alt="실시간 화면"></td>
</tr>
</table>

### 3.1 사진 한 장이 화면까지 가는 길

![실시간 화면 통신 블럭도](media/camera_block.gif)

**그림 읽는 법**: 이번에는 **왼쪽(RC카)에서 오른쪽(PC)으로** 데이터가 흐릅니다. 모터·LED와 **반대 방향**입니다. 마지막 ⑥ 칸은 **실제 실시간 화면 영상**입니다.

| 번호 | 위치 | 하는 일 |
|---|---|---|
| ① | RC카 | 카메라 칩이 사진을 찍고 **칩 안에서 바로 JPEG로 압축**한다 (800×600, 약 30KB) |
| ② | RC카 | 보드 안의 ROS 노드 `camera_pub`이 사진을 **CompressedImage 메시지**에 담아 **발행**한다 |
| ③ | RC카 → PC | micro-ROS가 사진을 **약 1.4KB 조각 20개 정도**로 나눠 Wi-Fi(UDP 8888)로 보낸다 |
| ④ | PC | **Agent**가 조각을 **사진 1장으로 다시 합쳐** `/rc_car/image/compressed` 토픽에 올린다 |
| ⑤ | PC | `camera_sub`가 **구독**해서 받은 JPEG를 **풀고(imdecode)** 창에 **띄운다(imshow)** |
| ⑥ | PC | 이 과정을 **1초에 약 16번** 반복한다 → 영상이 된다 |

**알아 두면 좋은 점**
- **압축(JPEG)이 중요합니다.** 압축하지 않은 800×600 사진은 1장에 약 **1.4MB**라서 Wi-Fi로 1초에 16장을 보낼 수 없습니다. JPEG로 약 **30KB**(약 50배 작음)가 되기 때문에 실시간 전송이 가능합니다. 그래서 메시지 타입도 `Image`가 아니라 **`CompressedImage`**를 썼습니다.
- **Reliable(신뢰성) 방식**이라 조각 하나가 빠지면 **다시 보냅니다.** 그래서 화면에 깨진 사진이 나오지 않습니다.
- 처음에는 micro-ROS 기본 설정 때문에 속도가 느렸고, 라이브러리를 다시 빌드해서 해결했습니다 ([5장](#5-문제점과-해결-과정) 1번).

<details>
<summary><b>한 장으로 보기: 사진 모양 변화 + 압축하는 이유 + 실제 속도 (펼치기)</b></summary>

<br>

![실시간 화면 흐름 한 장 요약](images/04_cam_flow.png)

</details>

### 3.2 직접 실행한 화면

실제로 실행하면서 캡처한 터미널 화면입니다. **빨간 박스**를 따라 보면 됩니다.

![실시간 화면 실행 화면](images/05_cam_screens.png)

<p align="center"><img src="media/camera_log.gif" width="600" alt="camera_sub 기록"><br><b>camera_sub 터미널</b>: 실행하면 1초마다 사진 크기 · fps · 바이트를 기록합니다</p>

<details>
<summary><b>직접 따라 해 보려면: 실시간 화면 실행 명령어 (펼치기)</b></summary>

**① PC 쪽 빌드 (처음 1번)**
```bash
# 이 폴더의 src/rc_car 를 ~/ros2_ws/src/rc_car 로 복사한 뒤
cd ~/ros2_ws
colcon build --packages-select rc_car
source install/setup.bash
```

**② RC카에 카메라 프로그램 올리기**
- `camera_pub.cpp`의 `ssid`, `password`(공유기)와 `agent_ip`(PC IP)를 자기 환경에 맞게 고칩니다.
- micro-ROS 라이브러리는 **조각 크기 1400, 조각 16개로 다시 빌드한 버전**이 필요합니다 ([5장](#5-문제점과-해결-과정) 1번).
```bash
~/microros_ws/ota/ota_upload.sh ~/ros2_ws/src/rc_car/src/camera_pub.cpp
```

**③ 실행 (터미널 2개)**
```bash
# 터미널 1: Agent (계속 켜 둠)
~/microros_ws/start_agent.sh

# 터미널 2: 실시간 화면
source ~/ros2_ws/install/setup.bash
ros2 run rc_car camera_sub
#   창을 더 크게: ros2 run rc_car camera_sub --ros-args -p show_width:=800
#   종료: 창을 클릭하고 q
```

**④ 연결 확인 (터미널 3)**
```bash
source /opt/ros/jazzy/setup.bash
ros2 node list --no-daemon --spin-time 3                              # /camera_pub, /camera_sub
ros2 topic info /rc_car/image/compressed --no-daemon --spin-time 3    # Publisher 1, Subscription 1
ros2 topic hz /rc_car/image/compressed                                # average rate: 약 16
```
> `ros2 topic hz`에는 `--no-daemon`을 붙이지 않습니다. `--spin-time 3`을 붙이는 이유는 5장 문제점 5번을 보세요.

</details>

### 3.3 소스코드 쉽게 보기

코드는 **2개 파일**입니다. RC카에서 도는 **보내는 코드**와 PC에서 도는 **받는 코드**입니다. 모터와 **반대**입니다.

| 파일 | 어디서 실행 | 한 줄 설명 |
|---|---|---|
| [`camera_pub.cpp`](src/rc_car/src/camera_pub.cpp) | RC카 보드 | 사진을 찍어 **계속 보낸다** (Publisher) |
| [`camera_sub.cpp`](src/rc_car/src/camera_sub.cpp) | PC | 사진을 **받아** 창에 띄운다 (Subscriber) |

![실시간 화면 코드](images/06_cam_code.png)

- **camera_pub**: 연결 관리는 모터·LED와 같은 "전화 통화" 구조이고, 연결된 동안 **사진 꺼내기 → 발행**을 쉬지 않고 반복합니다. 받는 쪽이 아니라서 **콜백이 없습니다.**
- **camera_sub**: 사진이 올 때마다 **콜백**이 실행되어 **풀기 → 창에 띄우기**를 합니다.
- 사진을 메시지에 **복사하지 않고** 카메라 버퍼를 직접 가리키게 해서, 작은 보드의 메모리와 시간을 아꼈습니다.

<details>
<summary><b>💬 RC카와 PC는 어떻게 대화하나: 실시간 화면 코드 4쌍 (펼치기)</b></summary>

<br>

![RC카와 PC는 어떻게 대화하나](images/07_cam_talk.png)

| 택배 | ROS 2 | 실시간 화면 |
|---|---|---|
| 상자 모양 | 메시지 타입 | `sensor_msgs/msg/CompressedImage` (`format` = "jpeg", `data` = 사진 바이트) |
| 보내는 사람 / 받는 사람 | 노드 | `camera_pub` (RC카) / `camera_sub` (PC) |
| 주소 | 토픽 | `/rc_car/image/compressed` |
| 보내기 / 도착 알림 | `publish()` / 콜백 | `rcl_publish()` / `callback()` |

RC카 코드와 PC 코드에 **같은 타입과 같은 토픽**이 들어 있기 때문에 서로 통신할 수 있습니다. 모터와 **방향만 반대**입니다.

</details>

<details>
<summary><b>📄 camera_pub.cpp 전체 코드 + 통신 부분 표시 (RC카 보드, 176줄) (펼치기)</b></summary>

<br>

![camera_pub.cpp 전체 코드 1/2](images/08_code_camera_pub_1.png)

![camera_pub.cpp 전체 코드 2/2](images/08_code_camera_pub_2.png)

> 코드가 길어서 사진을 **두 장(1~101줄, 102~176줄)**으로 나눴습니다.

| 번호 | 줄 | 통신에서 하는 일 |
|:---:|:---:|---|
| ① | 12–16 | micro-ROS 라이브러리와 **CompressedImage 타입**(`compressed_image.h`) 가져오기. 받는 쪽이 아니라서 executor는 없음 |
| ② | 20–24 | Wi-Fi와 Agent(PC) 주소, UDP 8888 |
| ③ | 48–52 | 통신 객체 선언: support, node, **publisher**, 보낼 사진을 담을 `img_msg` |
| ④ | 85–93 | **노드 camera_pub + Publisher 생성**: 토픽 `rc_car/image/compressed`, Reliable |
| ⑤ | 95–101 | 연결이 끊기면 통신 객체 정리 |
| ⑥ | 104–116 | `publish_frame()`: 사진 1장 꺼내기 → `data`가 사진을 가리키게 → **`rcl_publish()`** → 버퍼 돌려주기 |
| ⑦ | 124–130 | 메시지 고정 칸 채우기: `format = "jpeg"`, `frame_id` |
| ⑧ | 132–133 | **`set_microros_wifi_transports()`**: Wi-Fi로 Agent와 연결, Wi-Fi 절전 끄기 |
| ⑨ | 146–175 | ping으로 연결 관리, 연결된 동안 **`publish_frame()`을 계속 반복** |

카메라 설정(27–28줄, 59–83줄)은 통신이 아니라서 색칠하지 않았습니다. 해상도는 `FRAMESIZE_SVGA`(800×600), JPEG 품질은 10입니다.

파일로 보기: [`src/rc_car/src/camera_pub.cpp`](src/rc_car/src/camera_pub.cpp)

</details>

<details>
<summary><b>📄 camera_sub.cpp 전체 코드 + 통신 부분 표시 (PC, 71줄) (펼치기)</b></summary>

<br>

![camera_sub.cpp 전체 코드](images/08_code_camera_sub.png)

| 번호 | 줄 | 통신에서 하는 일 |
|:---:|:---:|---|
| ① | 6–8 | `rclcpp`, **CompressedImage 타입**(`compressed_image.hpp`), OpenCV 가져오기 |
| ② | 13 | 노드 **camera_sub** 생성 |
| ③ | 16–18 | **Subscriber 생성**: 토픽 `/rc_car/image/compressed`, 타입 CompressedImage, QoS 10, 사진이 오면 `callback` 실행 |
| ④ | 26–33 | `callback()`: **`msg->data`(JPEG 바이트)를 `imdecode`로 풀기** |
| ⑤ | 46–53 | 창 크기 맞추고 fps 글자 넣어 **`imshow`로 띄우기** |
| ⑥ | 64–67 | ROS 2 시작, **`spin()`으로 계속 받기**, 종료 |

파일로 보기: [`src/rc_car/src/camera_sub.cpp`](src/rc_car/src/camera_sub.cpp)

</details>

<details>
<summary><b>📄 CMakeLists.txt: 실시간 화면에 필요한 설정 (펼치기)</b></summary>

<br>

![CMakeLists.txt 카메라 부분](images/08_code_cmake_camera.png)

| 번호 | 줄 | 하는 일 |
|:---:|:---:|---|
| ① | 9, 11–12 | `rclcpp`, **`sensor_msgs`**(CompressedImage 타입이 든 패키지), **OpenCV** 찾기 |
| ② | 19–21 | `camera_sub` 실행 파일을 만들고 `sensor_msgs` 연결 + OpenCV 라이브러리 연결 |
| ③ | 23, 25–27 | `ros2 run rc_car camera_sub`으로 실행할 수 있게 설치 |

`camera_pub`는 ESP32용이라 여기서 빌드하지 않고 arduino-cli로 빌드합니다.

파일로 보기: [`src/rc_car/CMakeLists.txt`](src/rc_car/CMakeLists.txt)

</details>


> ⚠️ 깃허브에 올린 `led_sub.cpp`, `camera_pub.cpp`에서는 Wi-Fi 이름, 비밀번호, OTA 비밀번호를 `YOUR_...`로 바꿔 두었습니다.

---

## 4. 구현 결과

| 기능 | 결과 | 확인 방법 |
|---|---|---|
| LED 노드가 ROS 2에 접속 | ✅ | Agent 화면 `subscriber created`, `ros2 node list`에 `/led_sub` (2장 ②③) |
| LED 켜기·끄기·밝기 10단계 | ✅ | `ros2 topic echo`에 `data: 1`, `data: 0` (2장 ④), 2장의 영상, PWM 25~255 |
| 카메라 노드가 ROS 2에 접속 (발행자) | ✅ | Agent 화면 `publisher created`, `ros2 node list`에 `/camera_pub` (3.2 ②③) |
| 사진 발행과 수신 | ✅ | `Publisher count 1 / Subscription count 1` (3.2 ③) |
| 실시간 화면 800×600 | ✅ | camera_sub 창과 기록 (3.2 ④, GIF) |
| 속도 | ✅ 약 16장/초 | `ros2 topic hz` 평균 **16.4**, camera_sub 13~18 fps (3.2 ⑤) |
| HTTP 없이 ROS 2 토픽만 사용 | ✅ | 사진도 micro-ROS(Agent)로만 전달 |
| 연결이 끊기면 정리 후 자동 재연결 | ✅ | 모터와 같은 상태 관리. LED는 끊기면 꺼짐 |

---

## 5. 문제점과 해결 과정

구현하면서 실제로 부딪힌 문제와 해결 방법입니다.

| # | 문제 | 원인 | 해결 |
|---|---|---|---|
| 1 | **영상이 느림** (처음에는 640×480에서 1초에 약 11장) | micro-ROS 기본 라이브러리는 조각 크기가 **512바이트**, 한 번에 보낼 수 있는 조각이 **4개**라서 1초에 약 180KB가 한계 | micro_ros_arduino 라이브러리를 **조각 크기 1400바이트, 조각 16개**로 다시 빌드(Docker). 같은 Wi-Fi에서 **800×600, 1초에 약 16장**으로 개선 |
| 2 | 더 빠르게 하려고 사진을 직접 쪼개 **Best-effort**(다시 안 보냄)로 보내 봄 | 조각이 많이 빠지고, 조각 하나만 빠져도 사진 전체가 깨짐. Agent가 멈추기도 함 | **Reliable**(빠진 조각은 다시 보냄)을 그대로 쓰고, 1번 방법으로 속도를 올림 |
| 3 | 화면이 **위아래 거꾸로** 나옴 | 카메라가 차에 뒤집혀 달려 있음 | 카메라 설정에서 `set_vflip(1)` (위아래 뒤집기) |
| 4 | LED를 켜면 **삐 소리**가 남 | 기본 PWM 주파수(약 1kHz)가 귀에 들리는 소리 | PWM을 **20kHz**로 직접 설정 (사람 귀에 안 들림) |
| 5 | camera_sub를 켰는데 `Subscription count: 0`으로 나옴 | `--no-daemon`은 실행할 때마다 노드를 새로 찾는데, 찾는 시간이 짧아서 놓칠 때가 있음 | **`--spin-time 3`**을 붙여 3초 동안 찾게 함 |
| 6 | `ros2 topic hz ... --no-daemon`이 오류 | `hz` 명령에는 `--no-daemon` 옵션이 없음 | `hz`는 옵션 없이 실행 |
| 7 | LED와 카메라가 같은 PWM 장치를 쓸 수 있음 | 카메라가 LEDC **0번 채널**을 씀 | 나중에 합칠 것을 생각해 LED는 **7번 채널**을 사용 |

---

## 6. 남은 문제점과 개선 계획

| # | 남은 문제점 | 영향 | 개선 계획 |
|---|---|---|---|
| 1 | **해상도를 올리면 느려짐** | 800×600은 약 16장/초지만, 1280×720은 약 7장, 최대(1600×1200)는 4~5장 | 사람 인식처럼 필요한 일에 맞춰 해상도를 고르기. 더 필요하면 카메라를 더 좋은 보드로 옮기는 것을 검토 |
| 2 | **Wi-Fi 상태에 따라 fps가 흔들림** (13~18) | 공유기와 거리가 멀거나 다른 기기가 많으면 느려질 수 있음 | 외부 안테나 위치 조정, 공유기 채널 확인 |
| 3 | **사진에 찍은 시각(timestamp)을 넣지 않음** | 사진이 PC에 도착하기까지 얼마나 늦는지(지연 시간) 잴 수 없음 | `header.stamp`에 시각을 넣고 PC와 시간을 맞춰 지연 시간 측정 |
| 4 | **ESP32에는 펌웨어를 한 번에 1개만** 올릴 수 있음 | 지금은 모터, LED, 카메라를 **동시에 쓸 수 없음** | **하나의 펌웨어로 합칠 예정** (노드 1개에 구독자 2개 + 발행자 1개) |
| 5 | **Wi-Fi 비밀번호와 Agent IP가 코드에 들어 있음** | 공개하면 노출되고, IP가 바뀌면 다시 올려야 함 (깃허브 업로드본에서는 지움) | 비밀번호를 별도 파일(`secrets.h`)로 빼고, 고정 IP 사용 |

### 다음 단계
1. 모터, LED, 카메라를 **하나의 프로그램으로 합칩니다.** 그러면 화면을 보면서 RC카를 움직일 수 있습니다.
2. 카메라 영상으로 **사람을 인식(YOLO)**하고, 사람이 보이면 RC카가 멈추는 기능을 만듭니다.

---

## 7. 폴더 구성

```
12_02/
├── README.md                   ← 이 문서
├── images/                     ← 설명 그림
│   ├── 00_overview.png             무엇을 만들었나 (LED + 실시간 화면)
│   ├── 02_led_screens.png          LED: 직접 실행한 화면
│   ├── 03_code_led_pub.png         led_pub.cpp 전체 코드 (통신 부분 표시)
│   ├── 03_code_led_sub.png         led_sub.cpp 전체 코드 (통신 부분 표시)
│   ├── 03_code_cmake_led.png       CMakeLists.txt (LED 설정 표시)
│   ├── 04_cam_flow.png             사진 한 장이 화면까지 가는 길 (한 장 요약)
│   ├── 05_cam_screens.png          실시간 화면: 직접 실행한 화면
│   ├── 06_cam_code.png             실시간 화면 코드 쉽게 보기
│   ├── 07_cam_talk.png             RC카와 PC는 어떻게 대화하나 (코드 4쌍)
│   ├── 08_code_camera_pub_1.png    camera_pub.cpp 전체 코드 1~101줄 (통신 부분 표시)
│   ├── 08_code_camera_pub_2.png    camera_pub.cpp 전체 코드 102~176줄
│   ├── 08_code_camera_sub.png      camera_sub.cpp 전체 코드 (통신 부분 표시)
│   └── 08_code_cmake_camera.png    CMakeLists.txt (카메라 설정 표시)
├── media/                      ← 동작 영상 (소리 없는 GIF)
│   ├── camera_live.gif  camera_log.gif
│   ├── led_functions.gif (LED 4가지 기능을 한 영상으로)
│   └── led_block.gif  camera_block.gif (통신 블럭도 + 마지막 칸에 실제 영상)
├── scripts/
│   └── start_agent.sh          ← micro-ROS Agent 실행
└── src/rc_car/                 ← ROS 2 패키지 (LED + 카메라 부분)
    ├── CMakeLists.txt
    ├── package.xml
    └── src/
        ├── led_pub.cpp         ← PC: LED 밝기 보내는 코드
        ├── led_sub.cpp         ← RC카: LED 밝기 받는 코드 (micro-ROS)
        ├── led_sub.ino         ← 빈 파일 (arduino-cli가 폴더를 인식하게 하는 표시용)
        ├── camera_pub.cpp      ← RC카: 사진 보내는 코드 (micro-ROS)
        ├── camera_pub.ino      ← 빈 파일 (위와 같음)
        └── camera_sub.cpp      ← PC: 사진 받아서 창에 띄우는 코드
```
