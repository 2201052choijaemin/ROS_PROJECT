cmake_minimum_required(VERSION 3.16)
project(rc_car)

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(OpenCV REQUIRED)

# PC(WSL)에서 실행하는 노드만 colcon 으로 빌드 (led_pub, camera_sub)
# led_sub, camera_pub (.cpp + .ino) 는 ESP32용 -> arduino-cli 로 컴파일해서 ESP32에 업로드
add_executable(led_pub src/led_pub.cpp)
ament_target_dependencies(led_pub rclcpp std_msgs)

add_executable(camera_sub src/camera_sub.cpp)
ament_target_dependencies(camera_sub rclcpp sensor_msgs)
target_link_libraries(camera_sub ${OpenCV_LIBS})

install(TARGETS
  led_pub
  camera_sub
  DESTINATION lib/${PROJECT_NAME}
)

ament_package()
