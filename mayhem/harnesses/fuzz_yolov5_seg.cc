// yolov5 post-processing: nms -> process_mask (prototype tensor x mask coefficients) ->
// draw_mask_bbox, and draw_bbox, as yolov5_seg.cpp / yolov5_det.cpp run them on the network output.
#include "postprocess.h"
#include "det_input.h"

static const int kProtoSize = 32 * (kInputH / 4) * (kInputW / 4);

static const std::vector<float>& proto() {
    // The segmentation prototype tensor; fixed and read-only (the network's second output).
    static std::vector<float> p = [] {
        std::vector<float> v(kProtoSize);
        for (int i = 0; i < kProtoSize; i++)
            v[i] = ((i * 2654435761u) >> 24) / 128.0f - 1.0f;
        return v;
    }();
    return p;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    int w, h;
    std::vector<float> output;
    if (decode_detections<Detection>(data, size, kMaxNumOutputBbox, kNumClass, w, h, output))
        return -1;
    std::vector<std::vector<Detection>> res(1);
    nms(res[0], output.data(), kConfThresh, kNmsThresh);
    std::vector<cv::Mat> imgs{cv::Mat(h, w, CV_8UC3, cv::Scalar(0, 0, 0))};
    draw_bbox(imgs, res);
    auto masks = process_mask(proto().data(), kProtoSize, res[0]);
    cv::Mat img(h, w, CV_8UC3, cv::Scalar(64, 128, 192));
    std::unordered_map<int, std::string> labels;
    for (int i = 0; i < kNumClass; i++)
        labels[i] = "c" + std::to_string(i);
    draw_mask_bbox(img, res[0], masks, labels);
    return 0;
}
