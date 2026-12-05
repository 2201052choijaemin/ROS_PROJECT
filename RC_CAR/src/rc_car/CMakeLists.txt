cmake_minimum_required(VERSION 3.16)
project(rc_car)

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(geometry_msgs REQUIRED)   # Twist (모터)
find_package(std_msgs REQUIRED)        # Int32 (LED)
find_package(sensor_msgs REQUIRED)     # CompressedImage (카메라)
find_package(OpenCV REQUIRED)          # 사진 풀기(imdecode), 창 띄우기(imshow)

# PC(WSL)에서 실행하는 노드 rc_car_pub 만 colcon 으로 빌드한다.
# rc_car_sub (.cpp + .ino) 는 ESP32용이라 arduino-cli 로 컴파일해서 ESP32에 올린다.
add_executable(rc_car_pub src/rc_car_pub.cpp)
ament_target_dependencies(rc_car_pub rclcpp geometry_msgs std_msgs sensor_msgs)
target_link_libraries(rc_car_pub ${OpenCV_LIBS})

install(TARGETS rc_car_pub DESTINATION lib/${PROJECT_NAME})

ament_package()
