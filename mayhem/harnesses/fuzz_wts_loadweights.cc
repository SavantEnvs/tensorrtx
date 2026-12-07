// The .wts weight-file parser: loadWeights(path). Every model directory carries a copy of this
// parser (count, then per blob "<name> <size> <hex words...>"); superpoint/utils.cpp's copy is the
// one that builds without the TensorRT plugin runtime (the yolo copies sit in a TU that registers a
// CUDA plugin at load time).
//
// Precondition from loadWeights' own contract (rejected with -1): a positive blob count, the
// first integer of the file -- `assert(count > 0 && "Invalid weight map file.")` in
// superpoint/utils.cpp. Everything after it (names, sizes, hex words) goes to the parser unfiltered,
// including sizes it trusts for its malloc and reads after the stream has failed.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <unistd.h>
#include "utils.h"

static bool positive_count(const std::string& text) {
    std::istringstream in(text);
    int32_t count;
    in >> count;
    return in && count > 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string text(reinterpret_cast<const char*>(data), size);
    if (!positive_count(text))
        return -1;
    const char* tmp = getenv("TMPDIR");
    std::string path = std::string(tmp && *tmp ? tmp : "/tmp") + "/wts-XXXXXX";
    int fd = mkstemp(&path[0]);
    if (fd < 0)
        return 0;
    if (write(fd, data, size) != (ssize_t)size) {
        close(fd);
        unlink(path.c_str());
        return 0;
    }
    close(fd);
    auto weights = loadWeights(path);
    unlink(path.c_str());
    for (auto& kv : weights)
        free(const_cast<void*>(kv.second.values));
    return 0;
}
