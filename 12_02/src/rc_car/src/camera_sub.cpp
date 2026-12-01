// camera_sub: ESP32가 micro-ROS로 보낸 사진(/rc_car/image/compressed)을 받아서
//   1) OpenCV로 JPEG 압축 풀기 (cv::imdecode)
//   2) 창에 실시간 화면으로 띄우기 (cv::imshow) + 초당 몇 장(fps) 받는지 표시
// 창에서 q 를 누르면 종료
#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/compressed_image.hpp"
#include <opencv2/opencv.hpp>
#include <memory>

class CameraSub : public rclcpp::Node
{
public:
    CameraSub() : Node("camera_sub")
    {
        // ESP32 쪽 발행자가 reliable 이므로 기본 QoS 로 받음
        sub_ = create_subscription<sensor_msgs::msg::CompressedImage>(
            "/rc_car/image/compressed", 10,
            std::bind(&CameraSub::callback, this, std::placeholders::_1));
        // 창 가로 크기 (기본 480). 바꾸려면: ros2 run rc_car camera_sub --ros-args -p show_width:=640
        show_width_ = declare_parameter<int>("show_width", 480);
        last_ = now();
        RCLCPP_INFO(get_logger(), "/rc_car/image/compressed 기다리는 중... (창에서 q = 종료)");
    }

private:
    void callback(const sensor_msgs::msg::CompressedImage::SharedPtr msg)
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
            RCLCPP_INFO(get_logger(), "%dx%d, %.1f fps, 사진 %zu 바이트",
                        frame.cols, frame.rows, fps_, msg->data.size());
        }

        // 화면에 표시: 받은 해상도와 상관없이 창은 항상 가로 show_width 크기로 맞춤
        cv::Mat view;
        double scale = (double)show_width_ / frame.cols;
        cv::resize(frame, view, cv::Size(), scale, scale,
                   scale < 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
        cv::putText(view, cv::format("%.1f fps  %dx%d", fps_, frame.cols, frame.rows),
                    cv::Point(10, 30), cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(0, 255, 0), 2);
        cv::imshow("rc_car camera", view);
        if (cv::waitKey(1) == 'q') rclcpp::shutdown();
    }

    rclcpp::Subscription<sensor_msgs::msg::CompressedImage>::SharedPtr sub_;
    rclcpp::Time last_;
    int frames_ = 0;
    int show_width_ = 480;
    double fps_ = 0.0;
};

int main(int argc, char * argv[])
{
    rclcpp::init(argc, argv);
    rclcpp::spin(std::make_shared<CameraSub>());
    rclcpp::shutdown();
    cv::destroyAllWindows();
    return 0;
}
