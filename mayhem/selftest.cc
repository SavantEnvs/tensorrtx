// Known-answer checks of the tensorrtx CPU code the fuzz targets exercise, built with normal flags
// (mayhem/build.sh) and run by mayhem/test.sh. Each check prints "PASS <name>" or "FAIL <name>".
// One binary per model directory (the models define clashing symbols), selected by -DMODEL_*.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

static int failures = 0;
static void check(bool ok, const char* name) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok)
        failures++;
}

#if defined(MODEL_WTS)
#include "utils.h"
int main(int argc, char** argv) {
    std::string path = std::string(argc > 1 ? argv[1] : "/tmp") + "/selftest.wts";
    std::ofstream(path) << "2\nconv.weight 3 3f800000 40000000 c0400000\nconv.bias 1 0\n";
    auto w = loadWeights(path);
    check(w.size() == 2, "wts_blob_count");
    check(w["conv.weight"].count == 3 && w["conv.bias"].count == 1, "wts_blob_sizes");
    const float* f = (const float*)w["conv.weight"].values;
    check(f && f[0] == 1.0f && f[1] == 2.0f && f[2] == -3.0f, "wts_values");
    return failures ? 1 : 0;
}
#else
#include "postprocess.h"

static std::vector<float> one_tensor(const std::vector<Detection>& dets) {
    const int n = sizeof(Detection) / sizeof(float);
    std::vector<float> out(1 + kMaxNumOutputBbox * n, 0.0f);
    out[0] = dets.size();
    memcpy(&out[1], dets.data(), dets.size() * sizeof(Detection));
    return out;
}
static Detection det(float a, float b, float c, float d, float conf, float cls) {
    Detection x;
    memset(&x, 0, sizeof(x));
    x.bbox[0] = a; x.bbox[1] = b; x.bbox[2] = c; x.bbox[3] = d;
    x.conf = conf; x.class_id = cls;
    return x;
}

int main() {
#if defined(MODEL_YOLOV5)
    // yolov5 boxes are center_x, center_y, w, h.
    auto out = one_tensor({det(100, 100, 50, 50, 0.9f, 1), det(102, 101, 50, 50, 0.8f, 1),
                           det(300, 300, 40, 40, 0.7f, 2), det(10, 10, 5, 5, 0.2f, 3)});
    std::vector<Detection> res;
    nms(res, out.data(), 0.5f, 0.45f);
    check(res.size() == 2, "yolov5_nms_keeps_two");
    check(res.size() == 2 && res[0].conf == 0.9f && res[1].class_id == 2, "yolov5_nms_order");
    cv::Mat img(640, 640, CV_8UC3, cv::Scalar(0, 0, 0));
    cv::Rect r = get_rect(img, res[0].bbox);
    check(r == cv::Rect(75, 75, 50, 50), "yolov5_get_rect_identity");
    // A box inside the letterboxed area (network y in [185, 455] for h=50): the mapping holds
    // whether or not get_rect clamps to the image.
    cv::Mat img2(320, 640, CV_8UC3);
    float b2[4] = {100, 300, 50, 50};
    cv::Rect r2 = get_rect(img2, b2);
    check(r2 == cv::Rect(75, 115, 50, 50), "yolov5_get_rect_letterbox");
    std::vector<float> proto(32 * 160 * 160, 0.0f);
    auto masks = process_mask(proto.data(), proto.size(), res);
    check(masks.size() == 2 && masks[0].rows == 640 && std::fabs(masks[0].at<float>(100, 100) - 0.5f) < 1e-3,
          "yolov5_process_mask");
#else
    // yolov8 / yolo11 boxes are left, top, right, bottom.
    auto out = one_tensor({det(100, 100, 200, 200, 0.9f, 1), det(102, 101, 201, 199, 0.8f, 1),
                           det(300, 300, 340, 340, 0.7f, 2), det(10, 10, 20, 20, 0.2f, 3)});
    std::vector<Detection> res;
    nms(res, out.data(), 0.5f, 0.45f);
    check(res.size() == 2, "nms_keeps_two");
    check(res.size() == 2 && res[0].conf == 0.9f && res[1].class_id == 2, "nms_order");
    cv::Mat img(640, 640, CV_8UC3, cv::Scalar(0, 0, 0));
    cv::Rect r = get_rect(img, res[0].bbox);
    check(r == cv::Rect(100, 100, 100, 100), "get_rect_identity");
    cv::Mat img2(320, 640, CV_8UC3);
    float b2[4] = {-50, 100, 700, 500};
    cv::Rect r2 = get_rect(img2, b2);
    check(r2 == cv::Rect(0, 0, 640, 320), "get_rect_clamped");
    // draw_mask_bbox paints the box interior with the class colour where the mask is > 0.5.
    std::vector<Detection> one{res[0]};
    std::vector<cv::Mat> masks{cv::Mat(kInputH, kInputW, CV_32FC1, cv::Scalar(1.0f))};
    std::unordered_map<int, std::string> labels{{1, "bicycle"}};
    cv::Mat canvas(640, 640, CV_8UC3, cv::Scalar(0, 0, 0));
    draw_mask_bbox(canvas, one, masks, labels);
    cv::Vec3b px = canvas.at<cv::Vec3b>(150, 150);  // colour 0xFF9D97 -> bgr (0x97,0x9D,0xFF)/2
    check(px[0] == 0x97 / 2 && px[1] == 0x9D / 2 && px[2] == 0xFF / 2, "draw_mask_bbox_fill");
    check(canvas.at<cv::Vec3b>(400, 400) == cv::Vec3b(0, 0, 0), "draw_mask_bbox_outside");
#if defined(MODEL_YOLO11)
    out[1 + 89] = 0.0f;  // angle of the first box (Detection has 90 floats; angle is last)
    std::vector<Detection> res_obb;
    nms_obb(res_obb, out.data(), 0.5f, 0.45f);
    check(res_obb.size() >= 2 && res_obb[0].conf == 0.9f, "nms_obb");
#endif
#endif
    return failures ? 1 : 0;
}
#endif
