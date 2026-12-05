#!/bin/bash
# ESP32 펌웨어(rc_car_sub)를 컴파일해서 Wi-Fi(OTA)로 올리는 스크립트 (WSL에서 실행)
#
# 사용: ./ota_upload.sh <rc_car_sub.cpp 경로> [ESP32 IP]
#   예: ./ota_upload.sh ~/ros2_ws/src/rc_car/src/rc_car_sub.cpp 192.168.0.201
#
# 처음 한 번은 USB로 올려야 합니다 (docs/SETUP.md 6단계). 그 뒤로는 이 스크립트로 USB 없이 올립니다.
# 아래 4줄은 자기 PC에 맞게 고치세요 (docs/SETUP.md 5단계에서 만든 경로).
CLI=/mnt/c/Users/$WINUSER/mros/arduino-cli.exe            # Windows용 arduino-cli 실행 파일
CFG='C:\Users\'"$WINUSER"'\mros\arduino-cli.yaml'          # arduino-cli 설정 (보드 코어/라이브러리 위치)
WORK=/mnt/c/Users/$WINUSER/mros                            # 짧은 Windows 경로 (긴 경로는 컴파일 실패)
OTA_PASSWORD=YOUR_OTA_PASSWORD                             # rc_car_sub.cpp 의 ArduinoOTA.setPassword 와 같게
set -e
[ -n "$WINUSER" ] || { echo "먼저 export WINUSER=<Windows 사용자 이름> 을 실행하세요"; exit 1; }
SRC="$1"; ESP_IP="${2:-192.168.0.201}"
NAME=$(basename "${SRC%.*}"); DIR=$(dirname "$SRC")
PC_IP=$(ip -4 addr show eth0 | awk '/inet /{print $2}' | cut -d/ -f1)
ESPOTA=$WORK/data/packages/esp32/hardware/esp32/2.0.17/tools/espota.py

# 1) .cpp + .ino 를 짧은 Windows 경로로 복사 (Windows 컴파일러는 WSL 경로를 못 읽음)
mkdir -p "$WORK/sketches/$NAME" "$WORK/build"
cp "$DIR/$NAME.cpp" "$DIR/$NAME.ino" "$WORK/sketches/$NAME/"
rm -f "$WORK/build/$NAME.ino.bin"

# 2) 컴파일 (보드: AI Thinker ESP32-CAM, 파티션 Minimal SPIFFS = OTA 공간 확보)
echo "== 1) 컴파일: $NAME =="
"$CLI" --config-file "$CFG" compile -b esp32:esp32:esp32cam:PartitionScheme=min_spiffs \
  --output-dir "C:\\Users\\$WINUSER\\mros\\build" "C:\\Users\\$WINUSER\\mros\\sketches\\$NAME"
[ -f "$WORK/build/$NAME.ino.bin" ] || { echo "컴파일 실패"; exit 1; }

# 3) Wi-Fi로 업로드 (ESP32 3232번 포트, PC 3233번 포트)
echo "== 2) 무선 업로드: $PC_IP -> $ESP_IP =="
python3 "$ESPOTA" -i "$ESP_IP" -I "$PC_IP" -p 3232 -P 3233 -a "$OTA_PASSWORD" -f "$WORK/build/$NAME.ino.bin"
echo "업로드 끝. ESP32가 다시 켜지고 Agent에 다시 연결됩니다."
echo "('Listen Failed'가 나오면 직전 업로드가 쓰던 포트가 아직 열려 있는 것이므로 몇 초 뒤 다시 실행)"
