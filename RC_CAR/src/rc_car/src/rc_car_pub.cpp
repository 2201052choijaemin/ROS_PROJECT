// rc_car_pub (PC): 모터 + LED + 실시간 화면을 합친 PC 쪽 노드 (ROS 2 노드 1개)
//   [발행] /rc_car/cmd_vel (geometry_msgs/Twist) <- 키보드 f b l r s, m 숫자   (motor_pub 과 같음)
//   [발행] /rc_car/led     (std_msgs/Int32)      <- 키보드 o x, L 숫자         (led_pub 과 같음)
//   [구독] /rc_car/image/compressed (sensor_msgs/CompressedImage) -> 창에 실시간 화면 (camera_sub 과 같음)
//
// 키보드 입력(std::cin)은 Enter 를 누를 때까지 기다리기 때문에,
// 그동안에도 사진을 받아서 화면에 띄우도록 ROS 처리(spin)는 별도 스레드에서 돌림.
//   메인 스레드: 키보드 입력 -> 발행
//   spin 스레드: 사진 도착 -> 압축 풀기 -> 창에 표시
#include "rclcpp/rclcpp.hpp"
#include "geometry_msgs/msg/twist.hpp"
#include "std_msgs/msg/int32.hpp"
#include "sensor_msgs/msg/compressed_image.hpp"
#include <opencv2/opencv.hpp>
#include <memory>
#include <iostream>
#include <thread>

class RcCarPub : public rclcpp::Node
{
public:
    RcCarPub() : Node("rc_car_pub")
    {
        auto qos_profile = rclcpp::QoS(rclcpp::KeepLast(10));
        // 발행 2개 (모터, LED)
        cmd_pub_ = create_publisher<geometry_msgs::msg::Twist>("/rc_car/cmd_vel", qos_profile);
        led_pub_ = create_publisher<std_msgs::msg::Int32>("/rc_car/led", qos_profile);
        // 구독 1개 (카메라). ESP32 쪽 발행자가 reliable 이므로 기본 QoS로 받음
        img_sub_ = create_subscription<sensor_msgs::msg::CompressedImage>(
            "/rc_car/image/compressed", qos_profile,
            std::bind(&RcCarPub::image_callback, this, std::placeholders::_1));
        // 창 가로 크기 (기본 480). 바꾸려면: ros2 run rc_car rc_car_pub --ros-args -p show_width:=640
        show_width_ = declare_parameter<int>("show_width", 480);
        last_ = now();
    }

    // ===== 모터: 키 -> Twist 발행 =====
    void send_motor(char key)
    {
        geometry_msgs::msg::Twist message;   // 기본값 0 = 정지
        if (key == 'f') message.linear.x = speed_;
        else if (key == 'b') message.linear.x = -speed_;
        else if (key == 'l') message.angular.z = speed_;
        else if (key == 'r') message.angular.z = -speed_;
        // 's' 는 모두 0 -> 정지
        cmd_pub_->publish(message);
        RCLCPP_INFO(get_logger(), "[모터] Publish: linear.x = %.2f, angular.z = %.2f",
            message.linear.x, message.angular.z);
    }
    // m 숫자: 모터 속도 단계 정하기 (1~10). 다음 주행 명령부터 적용
    void set_speed(int n)
    {
        if (n > 10) n = 10;
        if (n < 1) n = 1;
        speed_ = n;
        std::cout << "속도 " << n << "단계 (PWM " << int(n * 25.5) << "/255)" << std::endl;
    }

    // ===== LED: 키 -> Int32 발행 =====
    // o: 켜기 (지금 밝기 단계로), x: 끄기
    void send_led(char key)
    {
        std_msgs::msg::Int32 message;        // 기본값 0 = 끔
        if (key == 'o') { led_on_ = true;  message.data = level_; }
        else if (key == 'x') { led_on_ = false; message.data = 0; }
        led_pub_->publish(message);
        RCLCPP_INFO(get_logger(), "[LED] Publish: led = %d", message.data);
    }
    // L 숫자: LED 밝기 단계 정하기 (1~10). 켜져 있으면 바로 적용
    void set_led_level(int n)
    {
        if (n > 10) n = 10;
        if (n < 1) n = 1;
        level_ = n;
        std::cout << "밝기 " << n << "단계 (PWM " << int(n * 25.5) << "/255)" << std::endl;
        if (!led_on_) return;                // 꺼져 있으면 단계만 바꾸고 보내지 않음
        std_msgs::msg::Int32 message;
        message.data = level_;
        led_pub_->publish(message);
        RCLCPP_INFO(get_logger(), "[LED] Publish: led = %d", message.data);
    }

    // 종료 전: 차 멈추고 LED 끄기
    void stop_all()
    {
        cmd_pub_->publish(geometry_msgs::msg::Twist());
        led_pub_->publish(std_msgs::msg::Int32());
    }

private:
    // ===== 카메라: 사진 도착 -> 압축 풀기 -> 창에 표시 =====
    void image_callback(const sensor_msgs::msg::CompressedImage::SharedPtr msg)
    {
        // JPEG 바이트 -> OpenCV 이미지 (BGR)
        cv::Mat frame = cv::imdecode(msg->data, cv::IMREAD_COLOR);
        if (frame.empty()) {
            RCLCPP_WARN(get_logger(), "JPEG 해석 실패 (%zu 바이트)", msg->data.size());
            return;
        }

        // fps 계산 (1초마다 갱신)
        frames_++;
        double dt = (now() - last_).seconds();
        if (dt >= 1.0) {
            fps_ = frames_ / dt;
            frames_ = 0;
            last_ = now();
        }

        // 창 크기 맞추고 fps 글자 넣어서 표시
        cv::Mat view;
        double scale = (double)show_width_ / frame.cols;
        cv::resize(frame, view, cv::Size(), scale, scale,
                   scale < 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
        cv::putText(view, cv::format("%.1f fps  %dx%d", fps_, frame.cols, frame.rows),
                    cv::Point(10, 30), cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(0, 255, 0), 2);
        cv::imshow("rc_car camera", view);
        cv::waitKey(1);                      // 창 그리기 처리
    }

    rclcpp::Publisher<geometry_msgs::msg::Twist>::SharedPtr cmd_pub_;
    rclcpp::Publisher<std_msgs::msg::Int32>::SharedPtr led_pub_;
    rclcpp::Subscription<sensor_msgs::msg::CompressedImage>::SharedPtr img_sub_;
    double speed_ = 3.0;     // 처음 속도 3단계 (ESP32에서 x25.5 -> PWM 76)
    int level_ = 1;          // 처음 밝기 1단계 (플래시 LED가 매우 밝아서 낮게 시작)
    bool led_on_ = false;    // 지금 LED가 켜져 있는지
    rclcpp::Time last_;
    int frames_ = 0;
    int show_width_ = 480;
    double fps_ = 0.0;
};

int main(int argc, char * argv[])
{
    rclcpp::init(argc, argv);
    auto node = std::make_shared<RcCarPub>();

    // ROS 처리(사진 받기)는 별도 스레드에서 계속 돌림. 창도 이 스레드에서 만들었으니 여기서 닫음
    std::thread spin_thread([node]() {
        rclcpp::spin(node);
        cv::destroyAllWindows();
    });

    std::cout << "===== ESP32 RC카 조종 =====" << std::endl;
    std::cout << "[모터] f: 전진, b: 후진, l: 좌회전, r: 우회전, s: 정지, m 숫자: 속도 (예: m 5, 1~10단계)" << std::endl;
    std::cout << "[LED ] o: 켜기, x: 끄기, L 숫자: 밝기 (예: L 3, 1~10단계, 대문자 L)" << std::endl;
    std::cout << "[종료] q" << std::endl;

    char key;
    int n;
    while (rclcpp::ok() && std::cin >> key)
    {
        if (key == 'q') break;
        else if (key == 'f' || key == 'b' || key == 'l' || key == 'r' || key == 's') node->send_motor(key);
        else if (key == 'm' && std::cin >> n) node->set_speed(n);       // m 다음 숫자 = 모터 속도
        else if (key == 'o' || key == 'x') node->send_led(key);
        else if (key == 'L' && std::cin >> n) node->set_led_level(n);   // L 다음 숫자 = LED 밝기
        else {
            std::cin.clear();                                           // 숫자 자리에 글자가 오면 입력 초기화
            std::cin.ignore(1000, '\n');                               // 그 줄의 남은 글자 버리기
            std::cout << "f b l r s, m 숫자 (모터), o x, L 숫자 (LED), q (종료) 중 하나를 입력하세요." << std::endl;
        }
    }

    node->stop_all();        // 종료 전에 차 멈추고 LED 끄기
    rclcpp::shutdown();
    spin_thread.join();
    return 0;
}
