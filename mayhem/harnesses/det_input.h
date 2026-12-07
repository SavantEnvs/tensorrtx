// Shared input decoding for the tensorrtx post-processing harnesses.
//
// In every model the CPU post-processing reads the raw output tensor that the network's yolo plugin
// writes: output[0] = number of detections (the plugin caps it at kMaxNumOutputBbox), followed by
// that many packed `Detection` records (see <model>/plugin/yololayer.cu / yolov5 yololayer.cu).
// Input layout: byte0, byte1 -> source image width/height (1..256); the rest -> whole Detection
// records, copied verbatim into that tensor.
//
// Preconditions from the plugin's contract (rejected with -1, never patched): each record's class_id
// is an argmax index, i.e. an integer in [0, kNumClass), and every value is a finite float of the
// magnitude a network produces (|v| <= 1e5) — the post-processing casts them to int.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

template <typename Det>
static int decode_detections(const uint8_t* data, size_t size, int max_boxes, int num_class, int& img_w,
                             int& img_h, std::vector<float>& output) {
    if (size < 2)
        return -1;
    img_w = data[0] + 1;
    img_h = data[1] + 1;
    data += 2;
    size -= 2;
    const size_t det_floats = sizeof(Det) / sizeof(float);
    size_t n = size / sizeof(Det);
    if (n > (size_t)max_boxes)
        n = max_boxes;
    output.assign(1 + (size_t)max_boxes * det_floats, 0.0f);
    output[0] = (float)n;
    if (n)
        memcpy(&output[1], data, n * sizeof(Det));
    for (size_t i = 0; i < n * det_floats; i++) {
        float v = output[1 + i];
        if (!std::isfinite(v) || std::fabs(v) > 1e5f)
            return -1;
    }
    for (size_t i = 0; i < n; i++) {
        const Det* d = reinterpret_cast<const Det*>(&output[1 + i * det_floats]);
        if (d->class_id < 0 || d->class_id >= num_class || d->class_id != std::floor(d->class_id))
            return -1;
    }
    return 0;
}
