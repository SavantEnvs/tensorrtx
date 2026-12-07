// yolo11 post-processing: oriented boxes (nms_obb -> draw_bbox_obb: probiou, get_corner,
// get_rect_obb) plus the seg/pose paths (nms -> draw_mask_bbox / draw_bbox_keypoints_line), as
// yolo11_obb.cpp / yolo11_seg.cpp / yolo11_pose.cpp run them on the network output.
#include "postprocess.h"
#include "det_input.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    int w, h;
    std::vector<float> output;
    if (decode_detections<Detection>(data, size, kMaxNumOutputBbox, kNumClass, w, h, output))
        return -1;
    std::vector<float> output_obb = output;
    std::vector<std::vector<Detection>> res_obb(1);
    nms_obb(res_obb[0], output_obb.data(), kConfThresh, kNmsThresh);
    std::vector<cv::Mat> imgs_obb{cv::Mat(h, w, CV_8UC3, cv::Scalar(0, 0, 0))};
    draw_bbox_obb(imgs_obb, res_obb);

    std::vector<std::vector<Detection>> res(1);
    nms(res[0], output.data(), kConfThresh, kNmsThresh);
    std::vector<cv::Mat> imgs_pose{cv::Mat(h, w, CV_8UC3, cv::Scalar(0, 0, 0))};
    std::vector<std::vector<Detection>> res_pose = res;
    draw_bbox_keypoints_line(imgs_pose, res_pose);

    std::vector<cv::Mat> masks;
    for (auto& d : res[0]) {
        cv::Mat m(kInputH, kInputW, CV_32FC1);
        for (int y = 0; y < kInputH; y++)
            for (int x = 0; x < kInputW; x++)
                m.at<float>(y, x) = 1.0f / (1.0f + expf(-d.mask[(x / 20 + y / 20) % 32]));
        masks.push_back(m);
    }
    cv::Mat img(h, w, CV_8UC3, cv::Scalar(64, 128, 192));
    std::unordered_map<int, std::string> labels;
    for (int i = 0; i < kNumClass; i++)
        labels[i] = "c" + std::to_string(i);
    draw_mask_bbox(img, res[0], masks, labels);
    return 0;
}
