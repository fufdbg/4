#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/image.hpp>
#include <cv_bridge/cv_bridge.h>
#include <memory>
#include "camera_publisher/camera_base.hpp"

class CameraNode : public rclcpp::Node {
public:
    CameraNode() : Node("camera_node") {
        // 1. 声明并获取参数（决定使用哪种相机）
        this->declare_parameter("camera_type", "hikvision"); 
        std::string camera_type = this->get_parameter("camera_type").as_string();

        // 2. 实例化具体相机（工厂逻辑略）
        // camera_ = std::make_shared<HikCamera>(); // 或者 MvCamera

        // 3. 创建发布者：必须使用 SensorDataQoS 保证实时性！
        publisher_ = this->create_publisher<sensor_msgs::msg::Image>(
            "camera/image_raw", rclcpp::SensorDataQoS());

        // 4. 打开相机并开始采集
        if (!camera_->open()) {
            RCLCPP_ERROR(this->get_logger(), "Failed to open camera!");
            return;
        }

        // 5. 启动一个独立的线程进行取图（避免阻塞 ROS 主线程）
        running_ = true;
        grab_thread_ = std::thread(&CameraNode::grabLoop, this);
    }

    ~CameraNode() {
        running_ = false;
        if (grab_thread_.joinable()) grab_thread_.join();
        if (camera_) camera_->close(); // 确保释放相机资源
    }

private:
    void grabLoop() {
        cv::Mat frame;
        uint64_t hw_timestamp;
        while (running_ && rclcpp::ok()) {
            // 这里的 grab 内部封装了阻塞式取图或从 SDK 回调队列中取图
            if (camera_->grab(frame, hw_timestamp)) {
                // 转换为 ROS 消息
                std_msgs::msg::Header header;
                header.stamp = this->now(); // 或使用 hw_timestamp 转换
                header.frame_id = "camera_optical_frame";

                auto msg = cv_bridge::CvImage(header, "bgr8", frame).toImageMsg();
                publisher_->publish(*msg);
            }
        }
    }

    rclcpp::Publisher<sensor_msgs::msg::Image>::SharedPtr publisher_;
    std::shared_ptr<CameraBase> camera_;
    std::thread grab_thread_;
    std::atomic<bool> running_{false};
};
