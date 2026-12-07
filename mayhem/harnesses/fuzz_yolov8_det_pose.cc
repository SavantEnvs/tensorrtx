// yolov8 detection/pose post-processing: nms -> draw_bbox / draw_bbox_keypoints_line (get_rect,
// get_rect_adapt_landmark), and the GPU-decode result path batch_process -> draw_bbox, as
// yolov8_det.cpp / yolov8_pose.cpp run them on the network output.
#include "postprocess.h"
#include "det_input.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    int w, h;
    std::vector<float> output;
    if (decode_detections<Detection>(data, size, kMaxNumOutputBbox, kNumClass, w, h, output))
        return -1;
    std::vector<std::vector<Detection>> res(1);
    nms(res[0], output.data(), kConfThresh, kNmsThresh);
    std::vector<cv::Mat> imgs{cv::Mat(h, w, CV_8UC3, cv::Scalar(0, 0, 0))};
    draw_bbox(imgs, res);
    std::vector<std::vector<Detection>> res_pose = res;
    std::vector<cv::Mat> imgs_pose{cv::Mat(h, w, CV_8UC3, cv::Scalar(0, 0, 0))};
    draw_bbox_keypoints_line(imgs_pose, res_pose);

    // The same bytes as the GPU decode/nms result array (count, then bbox_element floats per box:
    // l, t, r, b, conf, class, keep_flag), sized as yolov8_det.cpp allocates it.
    std::vector<float> decoded(1 + kMaxNumOutputBbox * bbox_element, 0.0f);
    size_t nf = (output.size() - 1);
    if (nf > decoded.size())
        nf = decoded.size();
    memcpy(decoded.data(), &output[1], nf * sizeof(float));
    if (decoded[0] < 0 || decoded[0] > kMaxNumOutputBbox)  // cuda_decode's atomic counter: 0..max_objects
        return 0;
    std::vector<std::vector<Detection>> res_gpu;
    std::vector<cv::Mat> imgs_gpu{cv::Mat(h, w, CV_8UC3, cv::Scalar(0, 0, 0))};
    batch_process(res_gpu, decoded.data(), 1, bbox_element, imgs_gpu);
    draw_bbox(imgs_gpu, res_gpu);
    return 0;
}
