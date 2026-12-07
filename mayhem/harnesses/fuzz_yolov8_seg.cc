// yolov8 segmentation post-processing: nms -> draw_mask_bbox (-> scale_mask, get_rect), the path
// yolov8_seg.cpp runs on the network output (and the one upstream fix e555c9f changed).
#include "postprocess.h"
#include "det_input.h"

static cv::Mat make_mask(const Detection& d) {
    // Stand-in for yolov8_seg.cpp's process_mask (defined in the CLI): a kInputH x kInputW float
    // mask built from the detection's own mask coefficients.
    cv::Mat m(kInputH, kInputW, CV_32FC1);
    for (int y = 0; y < kInputH; y++)
        for (int x = 0; x < kInputW; x++)
            m.at<float>(y, x) = 1.0f / (1.0f + expf(-d.mask[(x / 20 + y / 20) % 32]));
    return m;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    int w, h;
    std::vector<float> output;
    if (decode_detections<Detection>(data, size, kMaxNumOutputBbox, kNumClass, w, h, output))
        return -1;
    std::vector<Detection> res;
    nms(res, output.data(), kConfThresh, kNmsThresh);
    std::vector<cv::Mat> masks;
    for (auto& d : res)
        masks.push_back(make_mask(d));
    cv::Mat img(h, w, CV_8UC3, cv::Scalar(64, 128, 192));
    std::unordered_map<int, std::string> labels;
    for (int i = 0; i < kNumClass; i++)
        labels[i] = "c" + std::to_string(i);
    draw_mask_bbox(img, res, masks, labels);
    return 0;
}
