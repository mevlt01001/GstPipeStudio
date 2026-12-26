#include "gps_runtime/opencv.hpp"

#include <iostream>

int main(int argc, char** argv) {
    using namespace gps::runtime;
    std::string error;
    auto pipe = Pipeline::open(argc > 1 ? argv[1] : MOCK_PIPELINE_PATH, &error);
    const std::string in = argc > 1 ? "id_sink" : "sink_in", out = argc > 1 ? "id_src" : "src_out";
    if (!pipe || !pipe->enableFrameReader(out) || !pipe->start(&error)) {
        std::cerr << error << '\n';
        return 1;
    }
    cv::Mat pixels(7, 16, CV_8UC3);
    cv::randu(pixels, 0, 256);
    const auto roi = pixels(cv::Rect(1, 2, 11, 3));
    if (pushBgr(*pipe, in, cv::Mat()) || !pushBgr(*pipe, in, roi, 17, &error))
        return 2;
    auto frame = pipe->readFrame(out);
    if (!frame || frame->ptsNs != 17)
        return 3;
    auto copy = toBgr(*frame);
    frame->data.clear();
    if (copy.empty() || cv::norm(copy, roi, cv::NORM_INF) != 0 || !toBgr(*frame).empty())
        return 4;
    return 0;
}
