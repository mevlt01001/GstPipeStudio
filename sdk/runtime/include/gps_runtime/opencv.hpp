#pragma once

#include "gps_runtime/pipeline.hpp"

#include <opencv2/core.hpp>

#include <cstring>
#include <limits>
#include <regex>

namespace gps::runtime {

// Standard BGR video uses four-byte row alignment. An OpenCV ROI may have an
// unrelated step, so copy the actual pixels row by row.
inline bool pushBgr(Pipeline& pipe, const std::string& port, const cv::Mat& image, std::uint64_t ptsNs = 0, std::string* error = nullptr) {
    if (image.empty() || image.dims != 2 || image.type() != CV_8UC3) {
        if (error)
            *error = "Give a non-empty CV_8UC3 image.";
        return false;
    }
    const auto row = std::size_t(image.cols) * 3;
    const auto stride = (row + 3) & ~std::size_t(3);
    const auto caps =
        "video/x-raw,format=BGR,width=" + std::to_string(image.cols) + ",height=" + std::to_string(image.rows) + ",framerate=0/1";
    if (stride == row && image.isContinuous())
        return pipe.pushFrame(port, image.data, row * image.rows, ptsNs, caps, error);
    std::vector<std::uint8_t> pixels(stride * image.rows);
    for (int y = 0; y < image.rows; ++y)
        std::memcpy(pixels.data() + y * stride, image.ptr(y), row);
    return pipe.pushFrame(port, pixels.data(), pixels.size(), ptsNs, caps, error);
}

// Return an independent Mat. Reject planar, device or nonstandard layouts.
inline cv::Mat toBgr(const Frame& frame) {
    static const std::regex format(R"(,\s*format=(?:\(string\))?BGR(?:,|$))");
    static const std::regex width(R"(,\s*width=(?:\(int\))?([0-9]{1,9})(?:,|$))");
    static const std::regex height(R"(,\s*height=(?:\(int\))?([0-9]{1,9})(?:,|$))");
    std::smatch w, h;
    if (frame.caps.rfind("video/x-raw,", 0) != 0 || !std::regex_search(frame.caps, format) || !std::regex_search(frame.caps, w, width) ||
        !std::regex_search(frame.caps, h, height))
        return {};
    const int cols = std::stoi(w[1].str()), rows = std::stoi(h[1].str());
    const auto row = std::size_t(cols) * 3;
    const auto stride = (row + 3) & ~std::size_t(3);
    if (!cols || !rows || stride > std::numeric_limits<std::size_t>::max() / rows || frame.data.size() != stride * rows)
        return {};
    cv::Mat image(rows, cols, CV_8UC3);
    for (int y = 0; y < rows; ++y)
        std::memcpy(image.ptr(y), frame.data.data() + y * stride, row);
    return image;
}

} // namespace gps::runtime
