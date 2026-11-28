#pragma once
#include <opencv2/opencv.hpp>
#include <string>

class CameraBase {
public:
    virtual ~CameraBase() = default;
    virtual bool open(const std::string& serial_number = "") = 0; // 打开相机
    virtual bool grab(cv::Mat& image, uint64_t& timestamp) = 0;   // 获取一帧原图及硬件时间戳
    virtual void close() = 0;                                     // 释放相机
    virtual void setExposure(double exposure_time_ms) = 0;        // 设置曝光（可选）
};
