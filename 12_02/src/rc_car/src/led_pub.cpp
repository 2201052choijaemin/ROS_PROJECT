// led_pub: 키보드 입력 -> /rc_car/led 발행 (rc_pub과 같은 방식)
//   o: 켜기 (현재 밝기)  x: 끄기  q: 종료
//   +: 밝기 올리기  -: 밝기 내리기 (1~10단계, 보내는 값 = 단계 숫자, ESP32에서 x25.5 = PWM)
#include "rclcpp/rclcpp.hpp"       // ROS2의 C++ 노드 및 통신 기능 사용
#include "std_msgs/msg/int32.hpp" // 32비트 정수형 메시지 사용
#include <memory>                 // 스마트 포인터 및 make_shared 함수 사용
#include <iostream>               // 키보드 입력(cin) 및 화면 출력(cout) 사용

int main(int argc, char * argv[]) // 프로그램의 시작 함수 및 실행 인자 전달
{
    rclcpp::init(argc, argv);     // ROS2 통신 환경 초기화
    auto node = std::make_shared<rclcpp::Node>("led_pub"); // led_pub 이름의 ROS2 노드 생성
    auto qos_profile = rclcpp::QoS(rclcpp::KeepLast(10)); // 최근 메시지 최대 10개를 유지하도록 QoS 설정
    auto mypub = node->create_publisher<std_msgs::msg::Int32>( // 정수형 메시지를 발행하는 Publisher 생성
        "/rc_car/led", qos_profile); // 메시지를 발행할 토픽 이름 및 QoS 설정
    char key;                     // 사용자로부터 입력받은 키보드 문자 저장
    int level = 1;                // 초기 LED 밝기를 1단계로 설정 (플래시 LED가 밝으므로 낮게 시작)
    bool on = false;              // LED의 명령 상태 저장 (true = 켜짐, false = 꺼짐)
    std::cout << "o: 켜기, x: 끄기, q: 종료" << std::endl; // LED 제어 방법 출력
    std::cout << "+: 밝기 올리기, -: 밝기 내리기 (현재 " << level << "단계)" << std::endl; // 밝기 조절 방법 및 현재 밝기 단계 출력
    while (rclcpp::ok())          // ROS2 통신 환경이 정상인 동안 반복 실행
    {
        std::cin >> key;          // 키보드에서 문자 입력 후 Enter를 누르면 입력값 저장
        std_msgs::msg::Int32 message; // 정수형 메시지 객체 생성 (기본값 0 = LED 끄기)
        if (key == 'q') {         // q를 입력하면 프로그램 종료
            mypub->publish(message); // 종료 전에 값이 0인 메시지를 발행하여 LED 끄기
            break;                // while 반복문 종료
        }
        if (key == '+' || key == '-') { // + 또는 -를 입력하면 LED 밝기 조절
            level += (key == '+') ? 1 : -1; // +이면 밝기 1단계 증가, -이면 1단계 감소
            if (level > 10) level = 10;    // 최대 밝기를 10단계로 제한
            if (level < 1) level = 1;      // 최소 밝기를 1단계로 제한
            std::cout << "밝기 " << level << "단계 (PWM " << int(level * 25.5) << "/255)" << std::endl; // 변경된 밝기 단계 및 변환될 PWM 값 출력
            if (!on) continue;            // LED가 꺼진 명령 상태이면 밝기 단계만 변경하고 메시지는 발행하지 않음
            message.data = level;         // LED가 켜진 명령 상태이면 변경된 밝기를 메시지에 저장
        }
        else if (key == 'o') { on = true;  message.data = level; } // o 입력 시 LED 켜짐 상태로 변경하고 현재 밝기 단계 저장
        else if (key == 'x') { on = false; message.data = 0; }    // x 입력 시 LED 꺼짐 상태로 변경하고 메시지 값을 0으로 설정
        else {                    // 지정되지 않은 문자를 입력한 경우
            std::cout << "o, x, +, -, q 중 하나를 입력하세요." << std::endl; // 올바른 키보드 입력 방법 안내
            continue;            // 잘못된 명령은 발행하지 않고 다음 키보드 입력 대기
        }
        mypub->publish(message); // 설정된 LED 밝기 또는 끄기 명령을 /rc_car/led 토픽으로 발행
        RCLCPP_INFO(node->get_logger(), "Publish: led = %d", message.data); // ROS2 로그를 통해 발행한 LED 제어 값 출력
    }
    rclcpp::shutdown();           // ROS2 통신 종료 및 사용 자원 정리
    return 0;                    // 프로그램 정상 종료
}
