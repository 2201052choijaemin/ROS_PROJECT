// led_pub: 키보드 입력 -> /rc_car/led 발행 (rc_pub 과 같은 방식)
//   o: 켜기 (현재 밝기)  x: 끄기  q: 종료
//   +: 밝기 올리기  -: 밝기 내리기  (1~10단계, 보내는 값 = 단계 숫자, ESP32에서 x25.5 = PWM)
#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/int32.hpp"
#include <memory>
#include <iostream>

int main(int argc, char * argv[])
{
    rclcpp::init(argc, argv);
    auto node = std::make_shared<rclcpp::Node>("led_pub");
    auto qos_profile = rclcpp::QoS(rclcpp::KeepLast(10));
    auto mypub = node->create_publisher<std_msgs::msg::Int32>(
        "/rc_car/led", qos_profile);
    char key;
    int level = 1;        // 처음 밝기 1단계 (플래시 LED가 매우 밝아서 낮게 시작)
    bool on = false;      // 지금 LED가 켜져 있는지
    std::cout << "o: 켜기, x: 끄기, q: 종료" << std::endl;
    std::cout << "+: 밝기 올리기, -: 밝기 내리기 (현재 " << level << "단계)" << std::endl;
    while (rclcpp::ok())
    {
        std::cin >> key;
        std_msgs::msg::Int32 message;   // 기본값 0 = 끔
        if (key == 'q') {
            mypub->publish(message);     // 종료 전에 끄기
            break;
        }
        if (key == '+' || key == '-') {
            level += (key == '+') ? 1 : -1;
            if (level > 10) level = 10;
            if (level < 1) level = 1;
            std::cout << "밝기 " << level << "단계 (PWM " << int(level * 25.5) << "/255)" << std::endl;
            if (!on) continue;            // 꺼져 있으면 단계만 바꾸고 보내지 않음
            message.data = level;         // 켜져 있으면 바로 새 밝기 적용
        }
        else if (key == 'o') { on = true;  message.data = level; }
        else if (key == 'x') { on = false; message.data = 0; }
        else {
            std::cout << "o, x, +, -, q 중 하나를 입력하세요." << std::endl;
            continue;
        }
        mypub->publish(message);
        RCLCPP_INFO(node->get_logger(), "Publish: led = %d", message.data);
    }
    rclcpp::shutdown();
    return 0;
}
