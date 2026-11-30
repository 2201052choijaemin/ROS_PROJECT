// motor_pub: 키보드 입력 -> /rc_car/cmd_vel 발행 (pub1_3과 같은 방식)
//   f: 전진  b: 후진  l: 좌회전  r: 우회전  s: 정지  q: 종료
//   +: 속도 올리기  -: 속도 내리기 (1~10단계, 보내는 값 = 단계 숫자, ESP32에서 x25.5 = PWM)
#include "rclcpp/rclcpp.hpp"              // ROS2의 C++ 노드 및 통신 기능 사용
#include "geometry_msgs/msg/twist.hpp"  // 선속도(linear) 및 각속도(angular) 메시지 사용
#include <memory>                       // 스마트 포인터 및 make_shared 함수 사용
#include <iostream>                     // 키보드 입력(cin) 및 화면 출력(cout) 사용

int main(int argc, char * argv[])       // 프로그램의 시작 함수 및 실행 인자 전달
{
    rclcpp::init(argc, argv);            // ROS2 통신 환경 초기화
    auto node = std::make_shared<rclcpp::Node>("motor_pub"); // motor_pub 이름의 ROS2 노드 생성
    auto qos_profile = rclcpp::QoS(rclcpp::KeepLast(10));    // 최근 메시지 최대 10개를 유지하도록 QoS 설정
    auto mypub = node->create_publisher<geometry_msgs::msg::Twist>( // Twist 메시지를 발행하는 Publisher 생성
        "/rc_car/cmd_vel", qos_profile); // 메시지를 발행할 토픽 이름 및 QoS 설정
    char key;                           // 사용자로부터 입력받은 키보드 문자 저장
    double speed = 4.0;                 // 처음 속도 4단계 (ESP32에서 x25.5 -> PWM 102)
    std::cout << "f: 전진, b: 후진, l: 좌회전, r: 우회전, s: 정지, q: 종료" << std::endl; // 이동 방향 조작 방법 출력
    std::cout << "+: 속도 올리기, -: 속도 내리기 (현재 " << speed << "단계)" << std::endl; // 속도 조절 방법 및 현재 속도 출력
    while (rclcpp::ok())                // ROS2 통신 환경이 정상인 동안 반복 실행
    {
        std::cin >> key;                // 키보드에서 문자 입력 후 Enter를 누르면 입력값 저장
        geometry_msgs::msg::Twist message; // Twist 메시지 객체 생성 (모든 속도의 기본값은 0)
        if (key == 'q') {               // q를 입력하면 프로그램 종료
            mypub->publish(message);   // 종료 전에 모든 속도가 0인 정지 메시지 발행
            break;                     // while 반복문 종료
        }
        if (key == '+' || key == '-') { // + 또는 -를 입력하면 속도 조절
            speed += (key == '+') ? 1.0 : -1.0; // +이면 속도 1단계 증가, -이면 1단계 감소
            if (speed > 10.0) speed = 10.0;    // 최대 속도를 10단계로 제한
            if (speed < 1.0) speed = 1.0;      // 최소 속도를 1단계로 제한
            std::cout << "속도 " << speed << "단계 (PWM " << int(speed * 25.5) << "/255)" << std::endl; // 변경된 속도 단계 및 변환될 PWM 값 출력
            continue;                  // 이동 명령을 발행하지 않고 다음 키보드 입력 대기
        }
        if (key == 'f') message.linear.x = speed;         // f 입력 시 선속도를 양수로 설정하여 전진
        else if (key == 'b') message.linear.x = -speed;   // b 입력 시 선속도를 음수로 설정하여 후진
        else if (key == 'l') message.angular.z = speed;  // l 입력 시 각속도를 양수로 설정하여 좌회전
        else if (key == 'r') message.angular.z = -speed; // r 입력 시 각속도를 음수로 설정하여 우회전
        else if (key == 's') {}                          // s 입력 시 모든 속도를 기본값 0으로 유지하여 정지
        else {                                          // 지정되지 않은 문자를 입력한 경우
            std::cout << "f, b, l, r, s, +, -, q 중 하나를 입력하세요." << std::endl; // 올바른 입력 방법 안내
            continue;                                  // 잘못된 명령은 발행하지 않고 다음 입력 대기
        }
        mypub->publish(message);       // 설정된 Twist 이동 명령을 /rc_car/cmd_vel 토픽으로 발행
        RCLCPP_INFO(node->get_logger(), "Publish: linear.x = %.2f, angular.z = %.2f", // ROS2 로그를 통해 발행한 메시지 출력
            message.linear.x, message.angular.z); // 발행한 선속도와 각속도를 소수점 둘째 자리까지 출력
    }
    rclcpp::shutdown();                // ROS2 통신 종료 및 사용 자원 정리
    return 0;                          // 프로그램 정상 종료
}
