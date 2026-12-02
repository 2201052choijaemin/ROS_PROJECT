// camera_sub: ESP32가 micro-ROS로 보낸 사진(/rc_car/image/compressed)을 받아서
//   1) OpenCV로 JPEG 압축 풀기 (cv::imdecode)
//   2) 창에 실시간 화면으로 띄우기 (cv::imshow) + 초당 몇 장(fps) 받는지 표시
// 창에서 q를 누르면 종료
#include "rclcpp/rclcpp.hpp"                       // ROS2의 C++ 노드 및 통신 기능 사용
#include "sensor_msgs/msg/compressed_image.hpp"     // 압축 이미지 메시지 사용
#include <opencv2/opencv.hpp>                       // OpenCV 이미지 해석, 처리 및 화면 출력 기능 사용
#include <memory>                                  // 스마트 포인터 및 make_shared 함수 사용

class CameraSub : public rclcpp::Node                // ROS2 Node 클래스를 상속받아 카메라 구독자 클래스 정의
{
public:
    CameraSub() : Node("camera_sub")                // 생성자 실행 시 camera_sub 이름의 ROS2 노드 생성
    {
        // ESP32 쪽 발행자가 reliable이므로 기본 QoS로 받음
        sub_ = create_subscription<sensor_msgs::msg::CompressedImage>( // 압축 이미지 메시지를 수신하는 Subscriber 생성
            "/rc_car/image/compressed", 10,         // 구독할 토픽 이름 및 메시지 큐 크기 10 설정
            std::bind(&CameraSub::callback, this, std::placeholders::_1)); // 메시지 수신 시 callback 함수 실행하도록 연결
        // 창 가로 크기 (기본 480). 바꾸려면: ros2 run rc_car camera_sub --ros-args -p show_width:=640
        show_width_ = declare_parameter<int>("show_width", 480); // 화면에 표시할 이미지의 가로 크기를 ROS2 파라미터로 설정
        last_ = now();                              // FPS 계산을 위한 초기 시간 저장
        RCLCPP_INFO(get_logger(), "/rc_car/image/compressed 기다리는 중... (창에서 q = 종료)"); // 이미지 수신 대기 및 종료 방법 안내
    }

private:
    void callback(const sensor_msgs::msg::CompressedImage::SharedPtr msg) // 압축 이미지 메시지를 수신할 때 실행되는 콜백 함수
    {
        // JPEG 바이트 -> OpenCV 이미지 (BGR)
        cv::Mat frame = cv::imdecode(msg->data, cv::IMREAD_COLOR); // 수신된 JPEG 데이터를 압축 해제하여 BGR 컬러 이미지로 변환
        if (frame.empty()) {                       // 이미지 압축 해제에 실패했는지 확인
            RCLCPP_WARN(get_logger(), "JPEG 해석 실패 (%zu 바이트)", msg->data.size()); // 압축 해제 실패 메시지 및 수신 데이터 크기 출력
            return;                                // 현재 콜백 함수 종료 후 다음 이미지 수신 대기
        }

        // fps 계산 (1초마다 갱신)
        frames_++;                                 // 정상적으로 압축 해제한 이미지 프레임 수 증가
        double dt = (now() - last_).seconds();      // 마지막 FPS 계산 시점부터 현재까지의 경과 시간을 초 단위로 계산
        if (dt >= 1.0) {                           // 경과 시간이 1초 이상인지 확인
            fps_ = frames_ / dt;                   // 수신 프레임 수를 경과 시간으로 나누어 초당 프레임 수 계산
            frames_ = 0;                           // 다음 FPS 계산을 위해 프레임 수 초기화
            last_ = now();                         // 마지막 FPS 계산 시각을 현재 시각으로 갱신
            RCLCPP_INFO(get_logger(), "%dx%d, %.1f fps, 사진 %zu 바이트", // 이미지 해상도, FPS 및 데이터 크기 출력
                        frame.cols, frame.rows, fps_, msg->data.size()); // 이미지 가로, 세로, FPS, JPEG 데이터 크기 전달
        }

        // 화면에 표시: 받은 해상도와 상관없이 창은 항상 가로 show_width 크기로 맞춤
        cv::Mat view;                              // 화면에 표시할 크기로 변환된 이미지를 저장하는 객체
        double scale = (double)show_width_ / frame.cols; // 원본 이미지 가로 크기에 대한 화면 출력 크기의 비율 계산
        cv::resize(frame, view, cv::Size(), scale, scale, // 원본 이미지의 가로와 세로를 같은 비율로 조절하여 화면 비율 유지
                   scale < 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR); // 축소 시 INTER_AREA, 확대 시 INTER_LINEAR 보간법 사용
        cv::putText(view, cv::format("%.1f fps  %dx%d", fps_, frame.cols, frame.rows), // 화면에 현재 FPS 및 원본 이미지 해상도 표시
                    cv::Point(10, 30), cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(0, 255, 0), 2); // 글자 위치 (10,30), 글꼴, 크기 0.6, 초록색(BGR), 두께 2 설정
        cv::imshow("rc_car camera", view);          // rc_car camera 이름의 OpenCV 창에 이미지 출력
        if (cv::waitKey(1) == 'q') rclcpp::shutdown(); // 1ms 동안 키보드 입력 및 화면 이벤트를 처리하고 q 입력 시 ROS2 종료
    }

    rclcpp::Subscription<sensor_msgs::msg::CompressedImage>::SharedPtr sub_; // 압축 이미지 메시지를 수신하는 Subscriber 객체 저장
    rclcpp::Time last_;                            // 마지막 FPS 계산 시각을 저장하는 ROS2 시간 변수
    int frames_ = 0;                               // FPS 계산을 위한 수신 성공 프레임 수 (초기값 0)
    int show_width_ = 480;                         // 화면에 표시할 이미지의 기본 가로 크기 (480픽셀)
    double fps_ = 0.0;                             // 현재 계산된 초당 프레임 수 저장 (초기값 0.0)
};

int main(int argc, char * argv[])                   // 프로그램의 시작 함수 및 실행 인자 전달
{
    rclcpp::init(argc, argv);                       // ROS2 통신 환경 초기화
    rclcpp::spin(std::make_shared<CameraSub>());     // CameraSub 노드를 생성하고 이미지 수신 및 콜백 함수 반복 처리
    rclcpp::shutdown();                            // ROS2 통신 종료 및 사용 자원 정리
    cv::destroyAllWindows();                       // OpenCV에서 생성한 모든 이미지 출력 창 닫기
    return 0;                                      // 프로그램 정상 종료
}
