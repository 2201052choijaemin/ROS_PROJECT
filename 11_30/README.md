# 구현 1 (11/30): PC 키보드로 RC카 움직이기 (ROS 2 + micro-ROS)

<p align="center">
  <img src="media/forward.gif" width="170" alt="전진">
  <img src="media/backward.gif" width="170" alt="후진">
  <img src="media/left.gif" width="170" alt="좌회전">
  <img src="media/right.gif" width="170" alt="우회전">
  <img src="media/stop.gif" width="170" alt="정지">
</p>

> **한 문장 소개**: PC에서 키(`f`, `b`, `l`, `r`, `s`)를 누르면 **ROS 2** 명령이 **Wi-Fi**를 타고 RC카로 가서 바퀴가 움직입니다.
> RC카에 달린 작은 보드(**ESP32-CAM**) **안에서도 ROS 2가 돌아가게** 만든 것이 핵심입니다(**micro-ROS**).
>
> **이번 구현의 범위**: RC카를 **움직이는 부분(모터)**. LED와 카메라는 따로 만들어 시험하는 중이라 여기서는 다루지 않습니다.

---

## 목차

| 순서 | 내용 |
|---|---|
| [1. 무엇을 만들었나](#1-무엇을-만들었나) | 전체 그림, ROS 2 기본 단어 3개 |
| [2. micro-ROS와 Agent](#2-micro-ros와-agent-무엇이고-왜-썼나) | 무엇이고 왜 썼나 |
| [3. 연결 구조 (통신 블럭도)](#3-연결-구조-통신-블럭도) | PC, Wi-Fi, RC카가 어떻게 이어져 있나 |
| [4. 명령 하나가 바퀴까지 가는 길](#4-명령-하나가-바퀴까지-가는-길) | `f` 한 번에 데이터가 어떻게 바뀌나 |
| [5. 직접 실행한 화면](#5-직접-실행한-화면) | 실제 터미널 캡처 + 동작 영상 |
| [6. 소스코드 쉽게 보기](#6-소스코드-쉽게-보기) | 그림으로 보는 코드 |
| [7. 구현 결과](#7-구현-결과) | 동작별 영상, 결과 표 |
| [8. 문제점과 해결 과정](#8-문제점과-해결-과정) | 실제로 부딪힌 문제 |
| [9. 남은 문제점과 개선 계획](#9-남은-문제점과-개선-계획) | 앞으로 고칠 것 |
| [10. 폴더 구성](#10-폴더-구성) | 파일 위치 |

---

## 1. 무엇을 만들었나

![무엇을 만들었나](images/00_overview.png)

**쉽게 말하면**
- PC 프로그램 **motor_pub**이 키보드 입력을 "이동 명령"으로 바꿔 ROS 2 게시판(**토픽** `/rc_car/cmd_vel`)에 올립니다.
- RC카 보드 안의 프로그램 **motor_sub**가 그 게시판을 **구독**하고 있다가, 새 명령이 오면 바퀴 모터를 돌립니다.
- PC와 RC카 사이는 **Wi-Fi**로 이어져 있고, **micro-ROS Agent**가 둘 사이의 통역을 맡습니다(2장).

| 항목 | 내용 |
|---|---|
| 목표 | PC 키보드로 RC카의 **전진·후진·좌회전·우회전·정지**와 **속도(10단계)**를 조절한다 |
| 핵심 방식 | **micro-ROS**: RC카 보드(ESP32) **안에서 ROS 2 노드가 돌아가며** 명령을 **직접 받는다** |
| 사용 토픽 | `/rc_car/cmd_vel` (메시지 종류 `geometry_msgs/msg/Twist` = 이동 명령) |
| PC 쪽 노드 | `motor_pub` (C++): 키 입력을 이동 명령으로 바꿔 **발행** |
| RC카 쪽 노드 | `motor_sub` (C, micro-ROS): 명령을 **구독**해 모터를 돌림 |
| 중계 프로그램 | `micro-ROS Agent`: PC의 ROS 2와 RC카를 이어 주는 **통역사** |
| 안전 장치 | 명령 1번에 **2초만** 움직이고 자동 정지. 연결이 끊기면 **즉시 정지** |

<details>
<summary><b>사용한 하드웨어와 소프트웨어 (펼치기)</b></summary>

| 구분 | 내용 |
|---|---|
| RC카 | Keyestudio ESP32-CAM 카메라 로봇카 키트 (ESP32-CAM 보드, 모터 드라이버, DC 모터 2개, 18650 배터리) |
| PC | Windows 11, **WSL2 Ubuntu 24.04**, **ROS 2 Jazzy** |
| RC카 프로그램 개발 | arduino-cli, ESP32 코어 2.0.17, `micro_ros_arduino` v2.0.8-jazzy |
| 통신 | PC와 RC카가 **같은 2.4GHz 공유기**에 Wi-Fi로 연결 |

</details>

---

## 2. micro-ROS와 Agent: 무엇이고 왜 썼나

### 2.1 micro-ROS를 쓴 이유

이 프로젝트의 목표는 **ROS 2로 실제 하드웨어(RC카)를 제어하는 것**입니다. 그래서 처음부터 **ESP32 보드 안에서도 ROS 2가 돌아가도록** micro-ROS를 사용했습니다.

| 위치 | 실행하는 프로그램 | 역할 |
|---|---|---|
| PC (WSL, ROS 2) | `motor_pub` (C++, rclcpp) | 키 입력을 `/rc_car/cmd_vel` 토픽으로 **발행** |
| PC (WSL, ROS 2) | `micro-ROS Agent` | PC의 ROS 2와 ESP32 사이에서 메시지를 **통역** |
| ESP32-CAM | `motor_sub` (C, micro-ROS rclc). 직접 작성한 펌웨어 | 토픽을 **직접 구독**하고 모터 제어 |

**micro-ROS를 쓰면 좋은 점**
- **ESP32 자체가 ROS 2 노드 하나가 됩니다.** PC에서 `ros2 node list`를 치면 ESP32의 `motor_sub` 노드가 PC 노드와 똑같이 보입니다.
- **PC와 ESP32가 같은 방식(토픽 발행과 구독)으로 대화합니다.** 수업에서 배운 Publisher/Subscriber 구조가 PC 안에서 끝나지 않고 **보드까지 그대로 이어집니다.**
- 펌웨어(ESP32에서 돌아가는 프로그램)를 **직접 작성했기 때문에**, 명령을 받는 순간부터 모터에 전기 신호를 보내기까지 모든 과정을 이해하고 고칠 수 있습니다.
- 나중에 LED, 카메라, 센서를 붙일 때도 **토픽을 하나씩 추가하기만** 하면 됩니다.

### 2.2 micro-ROS Agent란?

**Agent는 PC에서 실행하는 중계 프로그램입니다. ESP32와 PC의 ROS 2 사이에서 통역사 역할을 합니다.**
micro-ROS는 **클라이언트와 Agent** 두 부분으로 나뉩니다.

| 구분 | 어디서 실행 | 하는 일 |
|---|---|---|
| **클라이언트** (`motor_sub`) | ESP32 | 가벼운 micro-ROS 라이브러리로 노드와 구독자를 만들고, 메시지를 받아 모터를 돌린다 |
| **Agent** (`micro_ros_agent`) | PC (WSL) | ESP32를 대신해서 PC의 ROS 2 네트워크에 참여하고, 두 쪽의 메시지를 서로 바꿔서 전달한다 |

```
 [PC: ROS 2 세상]                                       [ESP32]
 motor_pub ──(DDS)──▶ micro-ROS Agent ──(XRCE-DDS, Wi-Fi UDP 8888)──▶ motor_sub
  "평소처럼 토픽 발행"      "통역 + 대리 참여"                       "가벼운 ROS 노드"
```

### 2.3 Agent가 왜 필요한가?

**① ESP32는 ROS 2의 원래 통신 방식(DDS)을 그대로 쓸 수 없습니다.**
PC의 ROS 2 노드들은 **DDS**라는 통신 방식으로 서로를 찾고 메시지를 주고받습니다. DDS는 기능이 많은 대신 무겁고 메모리를 많이 씁니다.
ESP32는 메모리(RAM)가 **약 520KB**밖에 안 되는 작은 보드라서 DDS를 그대로 돌릴 수 없습니다.

**② 그래서 ESP32는 가벼운 XRCE-DDS를 쓰고, 무거운 일은 Agent가 대신합니다.**
- ESP32는 작은 패킷(**XRCE-DDS**)을 주고받는 일만 합니다.
- PC의 Agent는 그 패킷을 받아 **ESP32 대신 DDS 네트워크에 노드와 구독자를 만들어 두고**, 오가는 메시지를 두 형식 사이에서 바꿔 줍니다.
- 그래서 PC에서 `ros2 node list`를 치면 ESP32의 `motor_sub`가 PC 노드와 **똑같이** 보입니다.

**③ PC 쪽 코드를 바꿀 필요가 없습니다.**
`motor_pub`은 상대가 ESP32인지 모릅니다. 수업에서 turtlesim을 움직일 때처럼 **평소대로 토픽에 발행만** 하면 Agent가 ESP32까지 전달합니다.

**④ 연결 상태를 관리합니다.**
ESP32와 Agent는 **세션**으로 연결됩니다. 연결되면 Agent 화면에 `session established`가 뜹니다.
ESP32는 1초마다 Agent에게 ping을 보내 연결을 확인하고, 대답이 없으면 **모터를 멈춘 뒤 다시 연결을 시도**합니다.

> 정리하면, **ESP32에서 진짜 ROS 노드가 돌아가게 해 주는 것이 micro-ROS이고, 그 노드를 PC의 ROS 2 네트워크와 이어 주는 것이 Agent입니다.** Agent가 없으면 ESP32의 노드는 PC의 토픽을 받을 수 없습니다.


---

## 3. 연결 구조 (통신 블럭도)

![통신 블럭도](images/01_comm_block.png)

**그림 읽는 법**: 상자 하나가 기능 하나이고, 화살표는 데이터가 흐르는 방향입니다. 왼쪽(PC)에서 오른쪽(바퀴)으로 따라가면 됩니다.

| 번호 | 위치 | 하는 일 |
|---|---|---|
| ① | PC | 터미널에서 `motor_pub`을 실행하고 키(`f`·`b`·`l`·`r`·`s`)를 누른다 |
| ② | PC | `motor_pub`이 키를 **Twist 메시지**(이동 명령)로 바꿔 `/rc_car/cmd_vel`에 **발행**한다 |
| ③ | PC | **Agent**가 메시지를 RC카용 **작은 패킷**으로 바꿔 Wi-Fi(UDP 8888번)로 보낸다 |
| ④ | RC카 | 보드 안의 ROS 노드 `motor_sub`가 `/rc_car/cmd_vel`을 **구독**해 메시지를 받는다 |
| ⑤ | RC카 | 받은 숫자를 보고 어떤 동작인지 판단한다 |
| ⑥ | RC카 | 모터 핀 4개에 **PWM 신호**(전기 세기)를 내보내고, **2초 뒤 스스로 멈춘다** |
| ⑦ | 바퀴 | 모터 드라이버가 좌우 바퀴 모터를 돌린다 |

**주황색 점선 (연결 확인)**: RC카는 1초마다 Agent에게 "살아 있어?"라고 물어봅니다. 대답이 없으면 연결이 끊긴 것으로 보고 바로 멈춥니다.

---

## 4. 명령 하나가 바퀴까지 가는 길

![모터 구동 흐름](images/02_motor_flow.png)

키보드에서 `f`(전진)를 한 번 누르면, 같은 명령이 **모양을 바꿔 가며** 바퀴까지 전달됩니다.

| 단계 | 모양 | 예시 (속도 4단계) | 쉽게 말하면 |
|---|---|---|---|
| ① | 키보드 글자 | `'f'` | 사람이 누른 키 |
| ② | ROS 2 메시지 | `Twist { linear.x = 4.0 }` | "앞으로, 세기 4" 라고 적은 쪽지 |
| ③ | 작은 패킷 | Agent가 줄인 형태 | 작은 보드가 읽기 쉽게 줄인 쪽지 |
| ④ | Wi-Fi 신호 | 공유기를 거쳐 전달 | 무선으로 배달 |
| ⑤ | C 구조체 | RC카 안에서 다시 Twist로 풀림 | 쪽지를 다시 펼침 |
| ⑥ | 전기 신호(PWM) | `4 × 25.5 = 102` | 바퀴 모터에 0~255 세기로 전기를 줌 |

---

## 5. 직접 실행한 화면

실제로 실행하면서 캡처한 터미널 화면과 RC카 영상입니다. **빨간 박스**를 따라 보면 됩니다.

![직접 실행한 화면](images/03_run_screens.png)

<table>
<tr>
<td width="55%">

**③에서 `f`를 누르면 실제로 이렇게 움직입니다** ⏩

- PC 화면에 `Publish: linear.x = 4.00` 로그가 찍히는 순간 RC카가 앞으로 갑니다.
- 키는 **글자를 누른 뒤 Enter**를 쳐야 전달됩니다.
- 속도는 `+`와 `−` 키로 1~10단계 중에서 고릅니다. 처음 값은 4단계입니다. (단계별 세기는 6.3의 **속도 단계표** 참고)

</td>
<td width="45%" align="center"><img src="media/forward.gif" width="240" alt="f 전진"></td>
</tr>
</table>

<details>
<summary><b>직접 따라 해 보려면: 빌드, 업로드, 실행 명령어 (펼치기)</b></summary>

**① PC 쪽 빌드 (처음 1번)**
```bash
# 이 폴더의 src/rc_car 를 ~/ros2_ws/src/rc_car 로 복사한 뒤
cd ~/ros2_ws
colcon build --packages-select rc_car
source install/setup.bash
```

**② RC카에 프로그램 올리기**
- `motor_sub.cpp`의 `ssid`, `password`(공유기)와 `agent_ip`(PC IP)를 자기 환경에 맞게 고칩니다.
- 보드 설정: `esp32:esp32:esp32cam:PartitionScheme=min_spiffs`, 라이브러리: `micro_ros_arduino` (jazzy)
- 처음 한 번은 **USB**로 올리고, 그 뒤로는 **OTA**(Wi-Fi 무선 업로드)로 USB 없이 올립니다.

**③ 실행 (터미널 2개)**
```bash
# 터미널 1: Agent (계속 켜 둠) → 그다음 RC카 전원 ON
~/microros_ws/start_agent.sh          # 이 폴더의 scripts/start_agent.sh

# 터미널 2: 키보드 조종
source ~/ros2_ws/install/setup.bash
ros2 run rc_car motor_pub
#   f 전진 · b 후진 · l 좌회전 · r 우회전 · s 정지 · + / − 속도 · q 종료  (누른 뒤 Enter)
```

**④ 연결 확인 (터미널 3)**
```bash
source /opt/ros/jazzy/setup.bash
ros2 node list --no-daemon                     # /motor_pub, /motor_sub
ros2 topic info /rc_car/cmd_vel --no-daemon    # Publisher 1, Subscription 1
```
> `--no-daemon`을 붙이는 이유는 8장 문제점 2번을 보세요.

</details>

---

## 6. 소스코드 쉽게 보기

코드는 **2개 파일**이 전부입니다. PC에서 도는 **보내는 코드**와 RC카에서 도는 **받는 코드**입니다.

| 파일 | 어디서 실행 | 한 줄 설명 |
|---|---|---|
| [`motor_pub.cpp`](src/rc_car/src/motor_pub.cpp) | PC | 키를 읽어 이동 명령을 **보낸다** (Publisher) |
| [`motor_sub.cpp`](src/rc_car/src/motor_sub.cpp) | RC카 보드 | 이동 명령을 **받아** 바퀴를 돌린다 (Subscriber) |

### 6.1 motor_pub.cpp: 키를 누르면 명령이 나가기까지

![motor_pub 코드](images/04_pub_code.png)

- 하는 일은 **키 읽기, 명령 상자(Twist) 채우기, 게시판에 올리기** 세 가지뿐이고, 이것을 계속 반복합니다.
- `q`를 누르면 **정지 명령을 한 번 보내고** 끝납니다. 그래서 프로그램을 꺼도 차가 계속 달리지 않습니다.

### 6.2 motor_sub.cpp ①: 전원을 켜면 하는 일과 연결 관리

![motor_sub 연결 관리](images/05_sub_state.png)

- **setup()**: 전원을 켜면 **딱 한 번** 실행됩니다. 모터를 멈추고, Wi-Fi에 접속하고, Agent 주소를 기억합니다.
- **loop()**: **계속 반복**하면서 Agent와의 연결을 **전화 통화처럼** 관리합니다. 전화를 걸고, 통화하는 동안 확인하고, 끊기면 멈춘 뒤 다시 겁니다.
- 덕분에 **PC와 RC카 중 무엇을 먼저 켜도** 알아서 연결됩니다.

### 6.3 motor_sub.cpp ②: 명령을 받으면 바퀴를 어떻게 돌리나

![motor_sub 명령 처리](images/06_callback.png)

명령이 올 때마다 `cmd_callback()` 함수가 실행됩니다.
- **값의 부호(+/−)**로 **방향**을 정합니다. 예를 들어 `linear.x`가 +이면 전진, −이면 후진입니다.
- **값의 크기 × 25.5**로 **세기**를 정합니다. 4단계이면 PWM 102입니다.
- 정한 값을 핀 4개에 전기로 내보내고, **2초 알람**을 맞춥니다.

**속도 단계표**: 단계는 **1~10**이고, 처음 값은 **4단계**입니다. `+`/`−`를 한 번 누를 때마다 **1단계씩** 바뀌고, 모터 세기(PWM)는 **약 25.5씩** 올라갑니다.

| 단계 | 1 | 2 | 3 | **4 (처음)** | 5 | 6 | 7 | 8 | 9 | 10 (최대) |
|---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|
| PWM (0~255) | 25 | 51 | 76 | **102** | 127 | 153 | 178 | 204 | 229 | 255 |
| 최대 대비 | 10% | 20% | 30% | **40%** | 50% | 60% | 70% | 80% | 90% | 100% |

- 계산식은 `PWM = 단계 × 25.5`이고, 소수점은 버립니다. 예를 들어 3 × 25.5 = 76.5 → **76**입니다. 그래서 한 단계마다 25 또는 26씩 번갈아 올라갑니다.
- PWM은 모터에 주는 **전기의 세기**입니다. 255가 최대이고, 0이면 멈춥니다.
- **실제 바퀴 속도(m/s)는 측정하지 않았습니다.** 엔코더가 없어서 같은 단계라도 배터리 잔량이나 바닥 상태에 따라 실제 속도가 달라질 수 있습니다. 자세한 내용은 [9. 남은 문제점](#9-남은-문제점과-개선-계획)의 5번을 참고하세요.
- 1~10 밖으로는 바뀌지 않습니다. 10에서 `+`를 눌러도 10, 1에서 `−`를 눌러도 1입니다.

**실제 동작** (위 그림의 갈래가 실제로 이렇게 움직입니다)

| ⬆ 전진 | ⬇ 후진 | ↺ 좌회전 | ↻ 우회전 | ■ 정지 |
|:---:|:---:|:---:|:---:|:---:|
| `linear.x > 0` | `linear.x < 0` | `angular.z > 0` | `angular.z < 0` | 모두 0 |
| <img src="media/forward.gif" width="150"> | <img src="media/backward.gif" width="150"> | <img src="media/left.gif" width="150"> | <img src="media/right.gif" width="150"> | <img src="media/stop.gif" width="150"> |
| 두 바퀴 모두 앞으로 | 두 바퀴 모두 뒤로 | 왼쪽 ⬇ 오른쪽 ⬆<br>(위에서 볼 때 반시계) | 왼쪽 ⬆ 오른쪽 ⬇<br>(위에서 볼 때 시계) | 좌회전하다가 `s`를 누르면<br>2초가 되기 전에 바로 멈춤 |

<details>
<summary><b>더 알아보기: PC 코드와 RC카 코드는 왜 모양이 다른가 (펼치기)</b></summary>

| | PC: `motor_pub` | RC카: `motor_sub` |
|---|---|---|
| 언어와 라이브러리 | C++ / **rclcpp** | C / **rclc** (micro-ROS) |
| 메시지 타입 | `geometry_msgs::msg::Twist` | `geometry_msgs__msg__Twist` (C 구조체) |
| 메시지 받기 | `spin()` | `loop()`에서 `rclc_executor_spin_some()`을 계속 호출 |
| 메모리 | 필요할 때 할당 | 시작할 때 미리 만들어 두고 다시 씀 (작은 보드라서) |

둘 다 **같은 토픽 이름과 같은 메시지 타입**을 쓰기 때문에 서로 통신할 수 있습니다.

**두 코드를 한 장에 정리한 지도**

![코드 구조](images/07_code_structure.png)

</details>

### 6.4 PC와 RC카는 어떻게 대화하나 (통신 코드)

ROS 2 통신은 **택배**와 비슷합니다.

| 택배 | ROS 2 | 이 프로젝트 |
|---|---|---|
| 상자 모양 | 메시지 타입 | `geometry_msgs/msg/Twist` (칸 6개 중 `linear.x`, `angular.z` 사용) |
| 보내는 사람 / 받는 사람 | 노드 | `motor_pub` (PC) / `motor_sub` (RC카) |
| 주소 | 토픽 | `/rc_car/cmd_vel` |
| 보내기 / 도착 알림 | `publish()` / 콜백 | `mypub->publish()` / `cmd_callback()` |

PC 코드와 RC카 코드에 **같은 타입과 같은 토픽**이 들어 있기 때문에 서로 통신할 수 있습니다. 아래 그림에서 같은 색으로 칠한 부분이 양쪽에서 똑같아야 합니다.

<details>
<summary><b>💬 그림으로 보기: PC와 RC카는 어떻게 대화하나 (펼치기)</b></summary>

<br>

![PC와 RC카는 어떻게 대화하나](images/09_code_flow.png)

</details>

#### 전체 코드에서 통신 부분 찾아보기

전체 코드 사진에서 **통신을 맡은 줄을 색으로 칠하고 번호를 붙였습니다.** 오른쪽 설명 칸의 번호와 맞춰 보면 됩니다.

<details>
<summary><b>📄 motor_pub.cpp 전체 코드 + 통신 부분 표시 (PC, 50줄) (펼치기)</b></summary>

<br>

![motor_pub.cpp 전체 코드](images/08_code_motor_pub.png)

| 번호 | 줄 | 통신에서 하는 일 |
|:---:|:---:|---|
| ① | 4–5 | `rclcpp`(ROS 2 라이브러리)와 **Twist 타입**(`twist.hpp`) 가져오기 |
| ② | 11–12 | ROS 2 시작, 노드 **motor_pub** 생성 |
| ③ | 13 | QoS 설정 (최근 10개 보관) |
| ④ | 14–15 | **Publisher 생성**: 토픽 `/rc_car/cmd_vel`, 타입 Twist |
| ⑤ | 23, 35–38 | 보낼 Twist에 `linear.x` 또는 `angular.z` 채우기 |
| ⑥ | 25, 44 | **`publish()`로 발행** |
| ⑦ | 48 | ROS 2 종료 |

파일로 보기: [`src/rc_car/src/motor_pub.cpp`](src/rc_car/src/motor_pub.cpp)

</details>

<details>
<summary><b>📄 motor_sub.cpp 전체 코드 + 통신 부분 표시 (RC카 보드, 163줄) (펼치기)</b></summary>

<br>

![motor_sub.cpp 전체 코드](images/08_code_motor_sub.png)

| 번호 | 줄 | 통신에서 하는 일 |
|:---:|:---:|---|
| ① | 13–18 | micro-ROS 라이브러리(`rcl`, `rclc`)와 **같은 Twist 타입**(`twist.h`) 가져오기 |
| ② | 22–25 | Wi-Fi와 Agent(PC) 주소, UDP 8888 |
| ③ | 38–43 | 통신 객체 선언: support, node, subscription, executor, 받은 값을 담을 `cmd_msg` |
| ④ | 73–76 | `cmd_callback()`: 도착한 데이터를 Twist로 읽어 `linear.x` / `angular.z` 사용 |
| ⑤ | 88–98 | **노드 motor_sub + Subscriber 생성**, 메시지가 오면 콜백 실행하도록 등록 |
| ⑥ | 100–107 | 연결이 끊기면 통신 객체 정리 |
| ⑦ | 119 | **`set_microros_wifi_transports()`**: Wi-Fi로 Agent와 연결 |
| ⑧ | 139–161 | ping으로 연결 관리, **`spin_some()`으로 새 메시지 확인** |

파일로 보기: [`src/rc_car/src/motor_sub.cpp`](src/rc_car/src/motor_sub.cpp)

</details>

<details>
<summary><b>📄 CMakeLists.txt 전체 코드 + 통신에 필요한 설정 (22줄) (펼치기)</b></summary>

<br>

![CMakeLists.txt 전체 코드](images/08_code_cmakelists.png)

| 번호 | 줄 | 하는 일 |
|:---:|:---:|---|
| ① | 9–10 | `rclcpp`와 **`geometry_msgs`**(Twist 타입이 든 패키지) 찾기 |
| ② | 14–15 | `motor_pub` 실행 파일을 만들고 두 패키지 연결 → 코드에서 `twist.hpp`를 쓸 수 있음 |
| ③ | 17–20 | `ros2 run rc_car motor_pub`으로 실행할 수 있게 설치 |

`motor_sub`는 ESP32용이라 여기서 빌드하지 않고 arduino-cli로 빌드합니다.

파일로 보기: [`src/rc_car/CMakeLists.txt`](src/rc_car/CMakeLists.txt)

</details>


> ⚠️ 깃허브에 올린 `motor_sub.cpp`에서는 Wi-Fi 이름, 비밀번호, OTA 비밀번호를 `YOUR_...`로 바꿔 두었습니다.

---

## 7. 구현 결과

| 기능 | 결과 | 확인 방법 |
|---|---|---|
| RC카가 ROS 2 노드로 접속 | ✅ | Agent 화면 `session established`, `ros2 node list`에 `/motor_sub` (5장 ①②) |
| 명령 발행과 수신 | ✅ | `Publisher count 1 / Subscription count 1`, 키를 누르면 `Publish` 로그 (5장 ③) |
| 전진·후진·좌회전·우회전·정지 | ✅ | 6.3의 영상 5개 |
| 속도 10단계 조절 | ✅ | `+`/`−` 키, PWM 25~255 |
| 2초 자동 정지 | ✅ | 명령 1번이면 2초 뒤 스스로 멈춤 (6.3 그림 오른쪽 아래) |
| 연결이 끊기면 정지하고 자동 재연결 | ✅ | 상태 관리로 구현 (6.2). Agent가 늦게 켜져도 RC카가 계속 찾다가 접속 |
| OTA 무선 업로드 | ✅ | RC카에서 USB를 빼고 Wi-Fi로 프로그램 교체 |

---

## 8. 문제점과 해결 과정

구현하면서 실제로 부딪힌 문제와 해결 방법입니다.

| # | 문제 | 원인 | 해결 |
|---|---|---|---|
| 1 | WSL 안의 Agent에 ESP32가 접속하지 못함 | WSL2는 기본(NAT 모드)에서 PC와 다른 내부 IP를 써서, 공유기에 있는 ESP32가 WSL에 닿지 못함 | WSL을 **mirrored 네트워크 모드**로 바꿔 WSL이 PC와 같은 IP를 쓰게 함 |
| 2 | mirrored 모드에서 `ros2 node list` 같은 명령이 멈춤 | `ros2 daemon`(백그라운드 도우미)이 mirrored 모드에서 응답하지 않음 | 명령 뒤에 **`--no-daemon`**을 붙여 실행 |
| 3 | Agent 설치 스크립트 실패 | 관리자 권한(sudo)이 없고 rosdep이 초기화되지 않음 | Agent 소스를 받아 **`colcon build`로 직접 빌드** |
| 4 | ESP32 컴파일 실패 | Windows 경로 길이 제한(260자): 바탕화면 아래 폴더에서는 micro-ROS 헤더 경로가 너무 길어짐 | `C:\Users\user\mros`처럼 **짧은 경로**에서 컴파일 |
| 5 | 코드를 고칠 때마다 차에서 USB를 꽂아야 함 | | **OTA**를 넣고 파티션을 `min_spiffs`로 바꿔 Wi-Fi로 업로드 |
| 6 | OTA 업로드 중 "Listen Failed" | 직전 업로드가 쓰던 포트(3233)가 아직 열려 있음 | 몇 초 기다린 뒤 다시 시도 |
| 7 | 통신이 끊기면 차가 마지막 명령대로 계속 달릴 위험 | 정지 명령이 도착하지 않을 수 있음 | **2초 자동 정지**와 **연결이 끊기면 즉시 정지**를 추가 |
| 8 | 속도가 고정돼 있음 | 처음에는 PWM 170으로 고정 | 메시지 값에 **속도 단계**를 실어 보내도록 바꿈 (`+`/`−`, 10단계) |


---

## 9. 남은 문제점과 개선 계획

| # | 남은 문제점 | 영향 | 개선 계획 |
|---|---|---|---|
| 1 | **키를 누른 뒤 Enter를 쳐야 함** (`std::cin`) | 게임처럼 키를 누르고 있는 동안 계속 달리는 조작이 안 됨 | 터미널을 raw 모드로 바꿔 키를 바로 읽거나(teleop_twist_keyboard 방식), 누르고 있는 동안 명령을 반복 발행 |
| 2 | **명령 1번에 2초만** 움직임 | 오래 달리려면 키를 계속 다시 입력해야 함 | 1번과 함께 개선: PC가 주기적으로 명령을 보내고, ESP32는 "0.5초 동안 명령이 없으면 정지"하는 방식으로 변경 |
| 3 | **전진하면서 회전**(대각선 이동)이 안 됨 | `linear.x`를 먼저 검사하므로 둘 다 값이 있으면 회전이 무시됨 | 좌우 바퀴 속도를 `linear ± angular`로 따로 계산하는 **차동 구동** 방식으로 변경 |
| 4 | Twist에 **m/s가 아닌 "단계"**를 실어 보냄 | ROS 표준 의미와 달라서 다른 ROS 패키지(내비게이션 등)와 바로 연동할 수 없음 | 실제 속도(m/s)로 보내고, ESP32에서 PWM으로 변환 |
| 5 | **실제 바퀴 속도를 알 수 없음** (엔코더 없음) | 같은 PWM이라도 배터리 잔량이나 바닥에 따라 속도가 달라지고, 직진이 한쪽으로 휠 수 있음 | 엔코더나 IMU 센서를 추가해 속도를 보정 |
| 6 | **Agent IP가 코드에 고정**됨 | PC의 IP가 바뀌면 펌웨어를 다시 올려야 함. ESP32도 DHCP라 IP가 바뀔 수 있음 | 공유기에서 고정 IP를 할당하거나, 설정 값을 따로 저장 |
| 7 | **Wi-Fi 비밀번호가 코드에 들어 있음** | 코드를 공개하면 비밀번호가 노출됨 (깃허브 업로드본에서는 지움) | 비밀번호를 별도 파일(`secrets.h`)로 빼고 `.gitignore`에 추가 |
| 8 | **ESP32에는 펌웨어를 한 번에 1개만** 올릴 수 있음 | 지금은 모터, LED, 카메라 펌웨어가 따로 있어서 **동시에 쓸 수 없음** | 기능을 하나씩 이해한 뒤 **하나의 펌웨어로 합칠 예정** (노드 1개에 구독자 2개 + 발행자 1개) |


### 다음 단계
1. LED와 카메라(micro-ROS로 영상 전송)를 같은 방식으로 정리합니다. 각각 따로 구현은 끝났고, 다음 발표에서 설명합니다.
2. 모터, LED, 카메라를 **하나의 프로그램으로 합칩니다.**
3. 카메라 영상으로 **사람을 인식(YOLO)**하고, 사람이 보이면 멈추는 기능을 만듭니다.

---

## 10. 폴더 구성

```
11_30/
├── README.md                   ← 이 문서
├── images/                     ← 설명 그림
│   ├── 00_overview.png             무엇을 만들었나
│   ├── 01_comm_block.png           통신 블럭도
│   ├── 02_motor_flow.png           명령이 바퀴까지 가는 길
│   ├── 03_run_screens.png          직접 실행한 화면
│   ├── 04_pub_code.png             motor_pub 코드 그림
│   ├── 05_sub_state.png            motor_sub 연결 관리 그림
│   ├── 06_callback.png             motor_sub 명령 처리 그림
│   ├── 07_code_structure.png       코드 전체 지도
│   ├── 08_code_motor_pub.png       motor_pub.cpp 전체 코드 (통신 부분 표시)
│   ├── 08_code_motor_sub.png       motor_sub.cpp 전체 코드 (통신 부분 표시)
│   ├── 08_code_cmakelists.png      CMakeLists.txt 전체 코드 (통신 설정 표시)
│   └── 09_code_flow.png            PC와 RC카는 어떻게 대화하나 (통신 코드 4쌍)
├── media/                      ← 동작 영상 (소리 없는 GIF)
│   └── forward.gif  backward.gif  left.gif  right.gif  stop.gif
├── scripts/
│   └── start_agent.sh          ← micro-ROS Agent 실행
└── src/rc_car/                 ← ROS 2 패키지 (모터 부분)
    ├── CMakeLists.txt
    ├── package.xml
    └── src/
        ├── motor_pub.cpp       ← PC: 보내는 코드
        ├── motor_sub.cpp       ← RC카: 받는 코드 (micro-ROS)
        └── motor_sub.ino       ← 빈 파일 (arduino-cli가 폴더를 인식하게 하는 표시용)
```
