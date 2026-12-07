#!/usr/bin/env bash
#
# mayhem/build.sh — build this repo's fuzz harness(es). EDIT per repo.
#
# Runs inside the commit image (mayhem/Dockerfile) as `mayhem` in /mayhem. The base image
# (ghcr.io/savantenvs/base) already exports the build contract — use these, don't redefine:
#   CC, CXX             stock clang / clang++
#   LIB_FUZZING_ENGINE  -fsanitize=fuzzer   (link into each harness that has a LLVMFuzzer entry)
#   SANITIZER_FLAGS     -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
#                       (ASan + UBSan, both set to HALT — so Mayhem catches memory AND UB defects)
#   DEBUG_FLAGS         -g -gdwarf-3   (DWARF debug info — always on for fuzz/standalone builds,
#                       independent of the sanitizer off-switch; DWARF version must be < 4)
#   RUST_DEBUG_FLAGS    -C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3
#                       (thread through RUSTFLAGS on every cargo-fuzz build)
#   GO_DEBUG_FLAGS      -gcflags=all=-N -l
#                       (thread through go build / go-fuzz-build so the linked ELF keeps symbols)
#   SRC                 /mayhem (the repo source)
#
# Contract: build EVERYTHING here — one runnable binary per fuzz harness, AND the project's test
# suite (so mayhem/test.sh only has to RUN it, never compile). Keep it ADDITIVE (build upstream as
# upstream documents; don't edit upstream files). IMPORTANT: build the PROJECT ITSELF with
# $SANITIZER_FLAGS and $DEBUG_FLAGS (not just the harness) so the fuzzed code is instrumented
# AND carries DWARF < 4 symbols — otherwise ASan/UBSan only see the harness, not the library
# you're trying to find bugs in, and backtraces won't resolve project source lines. Build the TEST
# suite with the project's NORMAL flags (a clean, independent build) so test.sh stays an honest
# functional oracle and won't false-fail on benign UB. Leave the test binary/runner where test.sh
# expects it.
set -euo pipefail

# clang rejects SOURCE_DATE_EPOCH='' (empty) — it must be unset or a valid integer.
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

# Build knobs come from the ENVIRONMENT (overridable), with sane defaults — no if-statements,
# just parameter-expansion fallbacks. Default sanitizers are the base's ASan+UBSan (halting); override
# per build via the Dockerfile's `--build-arg SANITIZER_FLAGS="..."`.
# NB: SANITIZER_FLAGS uses `=` (no colon) on purpose — `=` only fills when the var is UNSET, so an
# explicit EMPTY value (`--build-arg SANITIZER_FLAGS=`) is honored and builds with NO sanitizers
# (useful when you want the program's natural crash / full backtrace, not an ASan report). The other
# knobs use `:=` (default on empty too). MAYHEM_JOBS sets build parallelism (falls back to nproc).
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
# DEBUG_FLAGS carries DWARF debug info INDEPENDENTLY of the sanitizer off-switch (so an empty
# SANITIZER_FLAGS still yields DWARF symbols). DWARF MUST be < 4 (Mayhem triage can't read >=4); clang-19's
# plain `-g` emits DWARF-5, so `-gdwarf-3` is explicit. Apply $DEBUG_FLAGS to the fuzz/harness/standalone
# builds (NOT the test/oracle build). Rust/Go carry the same intent via their language flags below.
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${RUST_DEBUG_FLAGS:=-C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3}"
: "${GO_DEBUG_FLAGS:=-gcflags=all=-N -l}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
# COVERAGE_FLAGS: empty by default → no effect on the normal oracle build. Set it via the Dockerfile's
# `--build-arg COVERAGE_FLAGS="-fprofile-instr-generate -fcoverage-mapping"` to instrument the TEST
# build for source-coverage measurement (how much of the project the test suite actually exercises —
# a quality signal for the oracle; complements the anti-reward-hack sabotage check). APPEND it to the
# test build's compile+link flags in step 3 (NOT the fuzz build); after `test.sh` runs, merge with
# `llvm-profdata` and report with `llvm-cov`. Empty value is honored (`=`, not `:=`).
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS RUST_DEBUG_FLAGS GO_DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

# tensorrtx has no top-level build: every model directory is its own CMake project that needs nvcc,
# libnvinfer and a GPU. The code that reads untrusted data on the CPU (the .wts weight parser and the
# post-processing that decodes the network's output tensor) only needs the TensorRT and CUDA runtime
# HEADERS plus OpenCV core/imgproc, so those sources are compiled directly. The headers are cached in
# the image (mayhem/Dockerfile, /opt/toolchains/deps); nothing is fetched here.
: "${CUDA_INC:=/opt/toolchains/deps/cuda-12.4/include}"
: "${TRT_INC:=/opt/toolchains/deps/tensorrt-8.6.1/include}"
OUT="$SRC/mayhem/build"          # gitignored by mayhem/.gitignore
mkdir -p "$OUT"
COMMON_INC=(-I"$SRC/mayhem/shim" -I"$SRC/mayhem/harnesses" -I"$TRT_INC" -I"$CUDA_INC" -I/usr/include/opencv4)
CV_LIBS=(-lopencv_imgproc -lopencv_core)
FUZZ_FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -O1 -std=c++17 -w"

$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/lsan_off.o"

# build_target <name> <model include dirs (space separated)> <project sources...>
build_target() {
  local name="$1" incs="$2"; shift 2
  local inc_flags=() d
  for d in $incs; do inc_flags+=(-I"$SRC/$d"); done
  # fuzzer: project sources instrumented for coverage (+ sanitizers) alongside the harness
  $CXX $FUZZ_FLAGS $LIB_FUZZING_ENGINE "${COMMON_INC[@]}" "${inc_flags[@]}" \
      "$SRC/mayhem/harnesses/$name.cc" "$@" "$OUT/lsan_off.o" "${CV_LIBS[@]}" -o "$OUT/$name"
  # standalone reproducer: same sources, run-once driver, no libFuzzer runtime
  $CXX $FUZZ_FLAGS "${COMMON_INC[@]}" "${inc_flags[@]}" \
      "$SRC/mayhem/harnesses/$name.cc" "$@" "$OUT/standalone_main.o" "$OUT/lsan_off.o" "${CV_LIBS[@]}" \
      -o "$OUT/$name-standalone"
}

build_target fuzz_yolov8_seg      "yolov8/include yolov8/plugin" "$SRC/yolov8/src/postprocess.cpp"
build_target fuzz_yolov8_det_pose "yolov8/include yolov8/plugin" "$SRC/yolov8/src/postprocess.cpp"
build_target fuzz_yolov5_seg      "yolov5/src"                   "$SRC/yolov5/src/postprocess.cpp"
build_target fuzz_yolo11_obb_seg  "yolo11/include yolo11/plugin" "$SRC/yolo11/src/postprocess.cpp"
build_target fuzz_wts_loadweights "superpoint"                   "$SRC/superpoint/utils.cpp"

# Functional oracle (mayhem/test.sh runs it): known-answer checks of the same code, NORMAL flags.
build_selftest() {
  local name="$1" def="$2" incs="$3"; shift 3
  local inc_flags=() d
  for d in $incs; do inc_flags+=(-I"$SRC/$d"); done
  $CXX -O1 -std=c++17 -w $COVERAGE_FLAGS -D"$def" "${COMMON_INC[@]}" "${inc_flags[@]}" \
      "$SRC/mayhem/selftest.cc" "$@" "${CV_LIBS[@]}" -o "$OUT/$name"
}
build_selftest selftest_yolov8 MODEL_YOLOV8 "yolov8/include yolov8/plugin" "$SRC/yolov8/src/postprocess.cpp"
build_selftest selftest_yolov5 MODEL_YOLOV5 "yolov5/src"                   "$SRC/yolov5/src/postprocess.cpp"
build_selftest selftest_yolo11 MODEL_YOLO11 "yolo11/include yolo11/plugin" "$SRC/yolo11/src/postprocess.cpp"
build_selftest selftest_wts    MODEL_WTS    "superpoint"                   "$SRC/superpoint/utils.cpp"
echo "build.sh: done"
