# 4
作业：编写相机取流与发布节点
抽象基类接口 camera_base.hpp 设计：
为不同品牌的工业相机提供一个统一的调用标准
#pragma once      一个预处理指令，告诉编译器，这个头文件在一个编译单元里只能被包含一次。防止因为多次 #include 导致类被重复定义而报错。
#include <opencv2/opencv.hpp>     引入 OpenCV 的核心头文件。因为下面 grab 函数的参数里用到了 cv::Mat（OpenCV 的图像矩阵类型），所以必须包含它。
#include <string>   引入 C++ 标准字符串库，因为 open 函数里用到了 std::string

class CameraBase {   定义了一个名叫 CameraBase 的类。
public:      访问修饰符。表示下面的这些函数和析构函数都是公开的，外界（比如 ROS 2 的节点代码）可以直接调用它们。
    virtual ~CameraBase() = default;   这是虚析构函数（virtual）。这是 C++ 多态里的一个铁律：如果一个类有虚函数，它的析构函数必须是虚函数。

= default 是 C++11 的语法，意思是让编译器自动生成一个默认的、空的析构函数。

为什么必须写 virtual？ 因为我们在外面通常会这样用：CameraBase* cam = new HikCamera();。当 delete cam 时，如果析构函数不是虚函数，它只会调用基类的析构，而不会调用 HikCamera 的析构函数，导致海康相机没被正确关闭，内存泄漏。加上 virtual 就能保证正确调用子类的析构。
    virtual bool open(const std::string& serial_number = "") = 0; // 打开相机       定义了一个纯虚函数 open。

virtual ... = 0：这叫纯虚函数。意思是 CameraBase 这个类自己不知道怎么实现 open（因为它连具体是哪个牌子的相机都不知道）。所以它把这个任务丢给子类（HikCamera 和 MvCamera）去实现。

const std::string& serial_number = ""：参数是一个字符串的常量引用（const & 避免拷贝，提高性能）。= "" 是默认参数，允许调用时不传参数（默认打开第一台找到的相机），也可以传入相机的序列号，指定打开哪一台。

bool：返回值表示打开是否成功。
    virtual bool grab(cv::Mat& image, uint64_t& timestamp) = 0;   // 获取一帧原图及硬件时间戳   纯虚函数，用于从相机获取一帧图像。

cv::Mat& image：这里用了引用（&）。也就是让子类直接把拿到的图像数据“塞”进你传进来的这个 cv::Mat 变量里，而不是通过返回值返回（因为图像太大，频繁返回值拷贝很慢）。

uint64_t& timestamp：同理，获取图像的同时，把相机硬件的时间戳通过引用的方式传回来。

= 0：纯虚函数，必须由子类实现。
    virtual void close() = 0;                                     // 释放相机     纯虚函数。要求子类实现停止采集、关闭设备、销毁句柄等操作。通常会在 ROS 2 节点的析构函数里调用它，确保程序退出时相机被释放，下次能正常启动。
    virtual void setExposure(double exposure_time_ms) = 0;        // 设置曝光（可选）   纯虚函数。要求子类实现设置相机曝光的逻辑。单位是毫秒（double 类型）。这在实际调参中非常常用，因为工业相机往往需要手动控制曝光时间，防止画面过曝或过暗。
};







ROS 2 节点与回调模型
1.头文件引入部分
#include <rclcpp/rclcpp.hpp>   引入 ROS 2 的 C++ 客户端库（核心头文件）。有了它，你才能使用 rclcpp::Node、create_publisher 以及日志打印等功能。
#include <sensor_msgs/msg/image.hpp>   引入 ROS 2 标准图像消息类型 sensor_msgs/msg/Image。这是作业要求发布的格式。
#include <cv_bridge/cv_bridge.h>   引入 OpenCV 与 ROS 2 消息互相转换的桥接库。因为相机 SDK 给你的是 cv::Mat（OpenCV 格式），而 ROS 2 需要的是 sensor_msgs::msg::Image，必须通过 cv_bridge 转换。
#include <memory>   引入 C++ 智能指针库（如 std::shared_ptr），用于自动管理内存，防止内存泄漏。
#include "camera_publisher/camera_base.hpp"   引入你自己写的相机抽象基类。这样节点代码只认 CameraBase 接口，不关心底层是海康还是迈德威视。
2.类的定义与构造函数
class CameraNode : public rclcpp::Node {    
public:  
    CameraNode() : Node("camera_node") {   定义一个名为 CameraNode 的类，继承自 ROS 2 的 Node 基类。在构造函数里，调用父类构造，将节点名字命名为 "camera_node"。
        // 1. 声明并获取参数（决定使用哪种相机）
        this->declare_parameter("camera_type", "hikvision"); 
        std::string camera_type = this->get_parameter("camera_type").as_string();     声明并获取 ROS 2 参数。这允许你在启动节点时通过命令行动态指定相机类型（例如 ros2 run xxx camera_node --ros-args -p camera_type:=mindvision），而不需要重新编译代码。默认值是 "hikvision"。

        // 2. 实例化具体相机（工厂逻辑略）
        // camera_ = std::make_shared<HikCamera>(); // 或者 MvCamera   这是一个占位注释。实际代码中，你需要根据上面获取的 camera_type 字符串，使用 if-else 或工厂模式来实例化对应的子类，并赋值给智能指针 camera_。

        // 3. 创建发布者：必须使用 SensorDataQoS 保证实时性！
        publisher_ = this->create_publisher<sensor_msgs::msg::Image>(
            "camera/image_raw", rclcpp::SensorDataQoS());    创建发布者。指定话题名为 "camera/image_raw"。重点在于 rclcpp::SensorDataQoS()：工业相机数据量大且高频，使用默认的 Reliable 策略会导致发送端积压；使用 SensorDataQoS（通常是 Best Effort 策略）能保证数据实时性，网络拥塞时丢弃旧帧，优先发送最新画面。

        // 4. 打开相机并开始采集
        if (!camera_->open()) {
            RCLCPP_ERROR(this->get_logger(), "Failed to open camera!");
            return;     调用相机的 open 接口。如果打开失败，打印红色错误日志，并直接 return 结束构造函数，不再启动后续的取流线程。
        }

        // 5. 启动一个独立的线程进行取图（避免阻塞 ROS 主线程）
        running_ = true;
        grab_thread_ = std::thread(&CameraNode::grabLoop, this);
    }
这是核心设计。将 running_ 标志置为 true。然后创建一个新的后台线程（std::thread），让这个线程去执行 CameraNode::grabLoop 函数。这样做的目的是防止阻塞主线程。如果在构造函数里直接死循环取图，ROS 2 系统将无法处理其他事件（比如按 Ctrl+C 退出）。
    ~CameraNode() {
        running_ = false;
        if (grab_thread_.joinable()) grab_thread_.join();
        if (camera_) camera_->close(); // 确保释放相机资源
    }
这是节点销毁时自动调用的析构函数，也是作业“正常退出释放相机”的核心。

running_ = false;：告诉后台取图线程停止死循环。

join()：主线程等待后台取图线程安全退出。

camera_->close();：调用相机的关闭接口，释放设备句柄。如果这一步不做，下次开机启动节点时，相机会提示“设备被占用”。
private:
    void grabLoop() {
        cv::Mat frame;
        uint64_t hw_timestamp;     定义 cv::Mat 用于接收图像，定义 uint64_t 用于接收时间戳。
        while (running_ && rclcpp::ok()) {    循环条件。running_ 是你自己控制的标志（析构时置为 false）；rclcpp::ok() 监听 ROS 2 状态（用户按 Ctrl+C 时会变 false）。
            // 这里的 grab 内部封装了阻塞式取图或从 SDK 回调队列中取图
            if (camera_->grab(frame, hw_timestamp)) {  调用相机接口获取一帧。这个函数内部封装了阻塞获取（如迈德威视）或从回调队列取图（如海康），只有拿到图才返回 true。
                // 转换为 ROS 消息
                std_msgs::msg::Header header;
                header.stamp = this->now(); // 或使用 hw_timestamp 转换
                header.frame_id = "camera_optical_frame";    组装 ROS 消息头。作业要求写明时间戳来源，这里使用了 this->now()，即 ROS 2 系统时间（如果要使用相机硬件时间，可以将其转换为 ROS 时间赋值给 header.stamp）。frame_id 是坐标系名称，在后续做视觉算法或手眼标定时非常重要。

                auto msg = cv_bridge::CvImage(header, "bgr8", frame).toImageMsg();
                publisher_->publish(*msg);    使用 cv_bridge 将 OpenCV 的 frame 转换成 ROS 2 消息。注意这里的编码 "bgr8"，这意味着传给它的 frame 必须是 BGR 三通道格式（如果传的是灰度图，要改成 "mono8"）。最后通过发布者将消息发出去。
            }
        }
    }

    rclcpp::Publisher<sensor_msgs::msg::Image>::SharedPtr publisher_;
    std::shared_ptr<CameraBase> camera_;
    std::thread grab_thread_;
    std::atomic<bool> running_{false};
};
这是类的成员变量。

publisher_：发布者智能指针。

camera_：相机基类智能指针（多态体现）。

grab_thread_：后台取图线程对象。

running_：特别注意使用了 std::atomic<bool>。因为后台线程和主线程（析构时）都会访问这个变量。std::atomic 保证了线程安全，防止因编译器优化导致后台线程一直看到旧的 true 而死循环。




