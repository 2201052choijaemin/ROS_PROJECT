cmake_minimum_required(VERSION 3.16) # 빌드에 필요한 최소 CMake 버전을 3.16으로 설정
project(rc_car)                     # ROS2 패키지 및 프로젝트 이름을 rc_car로 설정

if(NOT CMAKE_CXX_STANDARD)          # C++ 표준 버전이 설정되어 있지 않은 경우
  set(CMAKE_CXX_STANDARD 17)        # C++17 표준을 사용하도록 설정
endif()                             # 조건문 종료

find_package(ament_cmake REQUIRED)  # ROS2 패키지 빌드 시스템인 ament_cmake 검색
find_package(rclcpp REQUIRED)       # ROS2 C++ 노드 및 통신 라이브러리 검색
find_package(std_msgs REQUIRED)     # LED 제어에 사용하는 Int32 메시지 패키지 검색
find_package(sensor_msgs REQUIRED)  # 카메라에 사용하는 CompressedImage 메시지 패키지 검색
find_package(OpenCV REQUIRED)       # JPEG 압축 해제 및 영상 처리를 위한 OpenCV 라이브러리 검색

# PC(WSL)에서 실행하는 노드만 colcon으로 빌드 (led_pub, camera_sub)
# led_sub, camera_pub (.cpp + .ino)는 ESP32용 -> arduino-cli로 컴파일해서 ESP32에 업로드
add_executable(led_pub src/led_pub.cpp)           # led_pub.cpp를 컴파일하여 led_pub 실행 파일 생성
ament_target_dependencies(led_pub rclcpp std_msgs) # led_pub에 ROS2 C++ 및 정수형 메시지 패키지 의존성 설정

add_executable(camera_sub src/camera_sub.cpp)           # camera_sub.cpp를 컴파일하여 camera_sub 실행 파일 생성
ament_target_dependencies(camera_sub rclcpp sensor_msgs) # camera_sub에 ROS2 C++ 및 센서 메시지 패키지 의존성 설정
target_link_libraries(camera_sub ${OpenCV_LIBS})         # camera_sub 실행 파일에 OpenCV 라이브러리 연결

install(TARGETS                    # 빌드가 완료된 실행 파일의 설치 대상 지정
  led_pub                          # LED 제어 명령을 발행하는 실행 파일 설치
  camera_sub                       # 카메라 이미지를 수신하고 출력하는 실행 파일 설치
  DESTINATION lib/${PROJECT_NAME}  # lib/rc_car 경로에 실행 파일을 설치하여 ros2 run으로 실행 가능하게 설정
)

ament_package()                    # ROS2 패키지 등록 및 ament 빌드 설정 마무리
