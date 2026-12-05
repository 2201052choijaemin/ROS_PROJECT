# 🛠️ 따라 하기 — 처음부터 RC카 움직이기까지

이 문서대로 하면 빈 Windows PC에서 시작해 RC카를 키보드로 움직이고 화면을 볼 수 있습니다.
각 단계마다 **왜 하는지**를 같이 적었습니다. (실제 환경: Windows 11 · WSL2 Ubuntu 24.04 · ROS 2 Jazzy)

| 단계 | 할 일 | 어디서 | 한 번만? |
|---|---|---|---|
| 1 | WSL2 + mirrored 모드 | Windows | ✅ |
| 2 | ROS 2 Jazzy 설치 | WSL | ✅ |
| 3 | micro-ROS Agent 빌드 | WSL | ✅ |
| 4 | PC 노드 `rc_car_pub` 빌드 | WSL | 코드 바꿀 때마다 |
| 5 | arduino-cli + ESP32 코어 + micro_ros_arduino | Windows (WSL에서 호출) | ✅ |
| 6 | micro-ROS 라이브러리 다시 빌드 (MTU 1400) | Docker | ✅ |
| 7 | `rc_car_sub.cpp` 설정 고치기 | WSL | ✅ |
| 8 | 첫 업로드 (USB) → 이후 OTA | WSL | 첫 번만 USB |
| 9 | 실행 | WSL | 매번 |

---

## 1. WSL2 + mirrored 모드

**왜?** ROS 2는 Ubuntu에서 돌고, ESP32는 같은 공유기에 있는 **PC의 IP**로 Agent에 접속합니다. WSL 기본(NAT)은 PC 안의 가상망(172.x)이라 ESP32가 찾아올 수 없어서 **mirrored**(WSL = Windows와 같은 IP)로 바꿉니다.

```powershell
# PowerShell (관리자)
wsl --install -d Ubuntu-24.04
```

`C:\Users\<사용자>\.wslconfig` 파일을 만들고:

```ini
[wsl2]
networkingMode=mirrored
```

```powershell
wsl --shutdown      # 다시 켜면 적용
ipconfig            # Wi-Fi 어댑터의 IPv4 주소 = Agent IP (예: 192.168.0.188)
```

- Windows 방화벽에서 **UDP 8888 (Agent)**, **OTA 포트 3232 · 3233** 를 허용합니다.
- PC와 RC카는 **같은 2.4GHz 공유기**에 연결합니다 (ESP32는 5GHz 불가).

## 2. ROS 2 Jazzy 설치

**왜 Jazzy?** Ubuntu 24.04용 LTS 버전이고, micro-ROS도 `jazzy` 브랜치가 있습니다.
공식 문서(docs.ros.org → Jazzy → Installation → Ubuntu deb packages)대로 `ros-jazzy-desktop`을 설치합니다. OpenCV(`libopencv-dev`)는 같이 설치됩니다.

```bash
echo "source /opt/ros/jazzy/setup.bash" >> ~/.bashrc
```

## 3. micro-ROS Agent 빌드

**왜?** ESP32(XRCE-DDS)와 ROS 2(DDS)를 이어 주는 통역 프로그램입니다. 설치 스크립트 대신 **소스를 받아 colcon으로 직접 빌드**하면 sudo/rosdep 없이도 됩니다.

```bash
mkdir -p ~/microros_ws/src/uros && cd ~/microros_ws/src/uros
git clone -b jazzy https://github.com/micro-ROS/micro-ROS-Agent.git
git clone -b jazzy https://github.com/micro-ROS/micro_ros_msgs.git
cd ~/microros_ws
source /opt/ros/jazzy/setup.bash
colcon build
cp <이 저장소>/RC_CAR/scripts/start_agent.sh ~/microros_ws/ && chmod +x ~/microros_ws/start_agent.sh
```

실행 확인: `~/microros_ws/start_agent.sh` → `UDP agent initialization... port: 8888` 이 나오면 OK.

## 4. PC 노드 `rc_car_pub` 빌드

```bash
mkdir -p ~/ros2_ws/src
cp -r <이 저장소>/RC_CAR/src/rc_car ~/ros2_ws/src/
cd ~/ros2_ws
colcon build --packages-select rc_car
source install/setup.bash
```

`CMakeLists.txt`는 **`rc_car_pub`만** 빌드합니다. `rc_car_sub.cpp`는 ESP32용이라 colcon이 아니라 arduino-cli로 컴파일합니다.

## 5. arduino-cli + ESP32 코어 + micro_ros_arduino

**왜 Windows용 arduino-cli?** USB 첫 업로드 때 COM 포트를 Windows가 가지고 있어서, Windows 쪽 도구를 WSL에서 불러 쓰는 것이 가장 간단했습니다.
**왜 짧은 경로(`C:\Users\<사용자>\mros`)?** micro-ROS 라이브러리는 파일 경로가 길어서, 긴 폴더 안에 두면 Windows 경로 길이 제한(260자) 때문에 **컴파일이 실패**합니다.

1. `C:\Users\<사용자>\mros\` 폴더를 만들고 `arduino-cli.exe`를 넣습니다 (github.com/arduino/arduino-cli 릴리스).
2. 같은 폴더에 `arduino-cli.yaml`:

```yaml
directories:
  data: C:\Users\<사용자>\mros\data
  downloads: C:\Users\<사용자>\mros\staging
  user: C:\Users\<사용자>\mros\user
board_manager:
  additional_urls:
    - https://espressif.github.io/arduino-esp32/package_esp32_index.json
```

3. WSL에서:

```bash
export WINUSER=<Windows 사용자 이름>
CLI=/mnt/c/Users/$WINUSER/mros/arduino-cli.exe
CFG="C:\\Users\\$WINUSER\\mros\\arduino-cli.yaml"
$CLI --config-file "$CFG" core update-index
$CLI --config-file "$CFG" core install esp32:esp32@2.0.17
```

- **왜 2.0.17?** micro_ros_arduino 2.0.8-jazzy의 미리 빌드된 라이브러리가 ESP32 코어 **2.x**용입니다 (3.x는 API가 바뀌어 `ledcSetup` 등이 없음).

4. micro_ros_arduino **v2.0.8-jazzy** 를 `C:\Users\<사용자>\mros\user\libraries\micro_ros_arduino` 에 받습니다.

```bash
cd /mnt/c/Users/$WINUSER/mros/user/libraries
git clone -b v2.0.8-jazzy https://github.com/micro-ROS/micro_ros_arduino.git
```

5. (선택, 추천) `micro_ros_arduino/src/wifi_transport.cpp` 60번째 줄 `delay(1);` → `delayMicroseconds(100);`
   → 응답(ACK)을 1ms가 아니라 0.1ms 간격으로 확인해 사진 전송 대기 시간이 줄어듭니다.

## 6. micro-ROS 라이브러리 다시 빌드 (MTU 1400 · history 16 · heartbeat 10ms)

**왜?** 기본 라이브러리는 한 조각(MTU)이 **512바이트**라 30KB 사진이 약 60조각이 되어 느리고 들쭉날쭉합니다. 아래 3개를 바꿔 다시 빌드하면 **1.4KB × 약 20조각**으로 보내고, 빠진 조각을 더 빨리 다시 보냅니다. (근거: [CAMERA_HZ.md](CAMERA_HZ.md))

`micro_ros_arduino/extras/library_generation/colcon.meta` 에서:

| 항목 | 기본 | 바꾼 값 | 이유 |
|---|---|---|---|
| `-DUCLIENT_CUSTOM_TRANSPORT_MTU` | 512 | **1400** | Wi-Fi 패킷(1500B) 안에 들어가는 가장 큰 조각 |
| `-DRMW_UXRCE_STREAM_HISTORY_OUTPUT` | 4 | **16** | 30KB ÷ 1.4KB ≈ 22조각을 한 번에 보낼 수 있게. **32는 RAM 부족으로 실패** |
| `-DUCLIENT_MIN_HEARTBEAT_TIME_INTERVAL` | 100 | **10** (ms) | 빠진 조각을 알아채는 주기를 짧게 → 긴 멈춤 감소 |

Docker(Docker Desktop + WSL 연동)로 빌드합니다. **`MICROROS_LIBRARY_FOLDER=extras`** 를 꼭 넣어야 `extras/` 아래 설정을 읽습니다.

```bash
cd /mnt/c/Users/$WINUSER/mros/user/libraries/micro_ros_arduino
docker pull microros/micro_ros_static_library_builder:jazzy
docker run -it --rm -v $(pwd):/project --env MICROROS_LIBRARY_FOLDER=extras \
  microros/micro_ros_static_library_builder:jazzy -p esp32
```

끝나면 `src/esp32/libmicroros.a` 가 새로 만들어집니다 (원본은 미리 백업해 두기).

## 7. `rc_car_sub.cpp` 설정 고치기

`src/rc_car/src/rc_car_sub.cpp` 26~29줄, 276줄:

```cpp
char ssid[]     = "YOUR_WIFI_NAME";       // 공유기 이름 (2.4GHz)
char password[] = "YOUR_WIFI_PASSWORD";
char agent_ip[] = "192.168.0.188";        // 1단계 ipconfig 에서 본 PC IP
const uint16_t AGENT_PORT = 8888;
...
ArduinoOTA.setPassword("YOUR_OTA_PASSWORD");   // scripts/ota_upload.sh 의 OTA_PASSWORD 와 같게
```

ESP32 IP는 공유기가 정해 줍니다. 시리얼 모니터(115200)에 처음 나오는 IP를 적어 두거나, 공유기에서 **고정 IP**로 정해 두면 편합니다 (이 프로젝트: 192.168.0.201).

## 8. 업로드

### 8-1. 첫 업로드 (USB 한 번)

OTA 기능은 펌웨어 안에 있으므로, **처음 한 번은 USB**로 올려야 합니다. ESP32-CAM은 USB 포트가 없어서 USB-시리얼 보드(ESP32-CAM-MB 등)를 끼웁니다. 아래는 COM 포트가 `COM5`일 때입니다.

```bash
mkdir -p /mnt/c/Users/$WINUSER/mros/sketches/rc_car_sub
cp ~/ros2_ws/src/rc_car/src/rc_car_sub.{cpp,ino} /mnt/c/Users/$WINUSER/mros/sketches/rc_car_sub/
$CLI --config-file "$CFG" compile --upload -p COM5 \
  -b esp32:esp32:esp32cam:PartitionScheme=min_spiffs \
  "C:\\Users\\$WINUSER\\mros\\sketches\\rc_car_sub"
```

- **왜 `PartitionScheme=min_spiffs`?** OTA는 새 펌웨어를 받을 **빈 칸(두 번째 앱 영역)** 이 필요합니다. 기본 파티션은 그 칸이 작아서 펌웨어(약 1.5MB)가 안 들어갑니다.

### 8-2. 그 다음부터 (OTA, USB 없이)

```bash
cp <이 저장소>/RC_CAR/scripts/ota_upload.sh ~/  &&  chmod +x ~/ota_upload.sh
# ota_upload.sh 위쪽 OTA_PASSWORD 를 7단계와 같게 고치기
export WINUSER=<Windows 사용자 이름>
~/ota_upload.sh ~/ros2_ws/src/rc_car/src/rc_car_sub.cpp 192.168.0.201
```

| 증상 | 원인 | 해결 |
|---|---|---|
| `No response from the ESP` | RC카 전원이 꺼져 있음 / IP가 다름 | 전원 확인, 시리얼 모니터에서 IP 확인 |
| `Listen Failed` | 직전 업로드가 쓰던 포트가 아직 열림 | 몇 초 뒤 다시 |
| 컴파일 중 경로 오류 | 긴 Windows 경로 | 5단계의 짧은 경로 사용 |

## 9. 실행

```bash
# 터미널 1
~/microros_ws/start_agent.sh                 # RC카 전원 ON → 'session established'

# 터미널 2
source ~/ros2_ws/install/setup.bash
ros2 run rc_car rc_car_pub                    # 창 크기: --ros-args -p show_width:=640
```

`f` + Enter → 2초 전진, `o` + Enter → LED 켜기. 나머지 키와 확인 명령어는 [README 9장](../README.md#9-실행-방법--확인-명령어).

| 증상 | 확인할 것 |
|---|---|
| Agent에 아무것도 안 뜸 | 같은 공유기? `agent_ip`가 PC IP? 방화벽 UDP 8888? mirrored 적용(`wsl --shutdown`)? |
| `ros2 node list`에 `/rc_car_sub`가 없음 | `--no-daemon --spin-time 3` 붙이기 |
| 모터가 소리만 나고 안 움직임 | 속도 1단계(PWM 25)는 너무 약함 → `m 3` |
| 직진이 한쪽으로 휨 | `RIGHT_GAIN` 값을 0.01씩 조정 (오른쪽이 세면 낮추기) |
| 화면이 안 뜸 / 끊김 | 안테나 연결, 공유기와 거리, `ros2 topic hz /rc_car/image/compressed` |
