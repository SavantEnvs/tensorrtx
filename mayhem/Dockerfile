# syntax=docker/dockerfile:1.7
#
# Commit-image Dockerfile (SMALL form, PREFERRED) — builds ON TOP of the org C/C++ base
# image (ghcr.io/savantenvs/base). The base already provides debian + clang/llvm +
# libFuzzer/afl++ + the identities + the build-contract ENV, so this only adds the
# per-commit build (built on top of the prebuilt base, rather than building the toolchain in-image).
#
# Build (from the repo root):
#   DOCKER_BUILDKIT=1 docker build -f mayhem/Dockerfile \
#       --build-arg COMMIT=$(git rev-parse HEAD) \
#       [--build-arg SOURCE_DATE_EPOCH=$(date +%s)] \
#       -t mytag .

# The org base, pinned to a fixed DATE-tagged base (YYYYMMDD; shared by all integrations
# minted against it). Use the current dated tag; pin by digest in production: ...base@sha256:<digest>.
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
# SOURCE_DATE_EPOCH stays an ARG (available to build.sh); do NOT bake it as an ENV — an
# empty value breaks clang ("must be a non-negative decimal integer") both here and for
# any in-image rebuild. build.sh unsets it when empty.
ARG SOURCE_DATE_EPOCH

# Sanitizer override: the base exports SANITIZER_FLAGS (ASan+UBSan, halting) as the default.
# To change it for a build (e.g. ASan-only, or add MSan): --build-arg SANITIZER_FLAGS="...".
# Declare it WITHOUT a default (no '='): an undefaulted ARG lets the base ENV flow through to
# build.sh when not passed, and an explicit --build-arg overrides it. (An empty default — `=` —
# would instead shadow the base ENV and silently wipe the sanitizers.)
ARG SANITIZER_FLAGS
# Coverage (optional, off by default): instrument the TEST build to measure how much of the project
# the suite exercises — --build-arg COVERAGE_FLAGS="-fprofile-instr-generate -fcoverage-mapping".
# Empty by default (no effect on the normal oracle build); build.sh appends it to the test build only.
ARG COVERAGE_FLAGS=
# Build parallelism (optional). build.sh falls back to nproc when unset: --build-arg MAYHEM_JOBS=8
ARG MAYHEM_JOBS=

# If mayhem/build.sh needs EXTRA apt packages, install them as root before the build
# (re-pin to SOURCE_DATE_EPOCH first for reproducibility — repro-sources-list.sh ships
# in the base):
#   USER root
#   RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
#       apt-get update && apt-get install -yq --no-install-recommends <pkgs> \
#    && rm -rf /var/lib/apt/lists/*
#   USER mayhem

# Anything the upstream build would download, or a library apt lacks or ships at the wrong version, is
# built once from pinned source into a static prefix under /opt/toolchains/deps/<name>-<version>/
# (root-owned, world-readable, no .so); build.sh just points at it, e.g. via PKG_CONFIG_PATH
# (SPEC §6.2 item 19). The source stays in $d/src and the build runs out of tree with -gdwarf-3, so
# backtraces show /opt/toolchains/deps/... paths and the harness binary stays DWARF <= 3. Example:
#   USER root
#   ARG JANSSON_VER=2.14.1
#   ARG JANSSON_SHA256=<sha256 of the tarball>
#   RUN d=/opt/toolchains/deps/jansson-${JANSSON_VER} && mkdir -p "$d/src" /tmp/dep-build \
#    && curl -fsSL -o /tmp/dep.tgz \
#         https://github.com/akheron/jansson/releases/download/v${JANSSON_VER}/jansson-${JANSSON_VER}.tar.gz \
#    && echo "${JANSSON_SHA256}  /tmp/dep.tgz" | sha256sum -c - \
#    && tar -xzf /tmp/dep.tgz --strip-components=1 -C "$d/src" && cd /tmp/dep-build \
#    && "$d/src/configure" --prefix="$d" --disable-shared --enable-static CFLAGS="-O2 -g -gdwarf-3" \
#    && make -j"$(nproc)" install \
#    && cd / && rm -rf /tmp/dep-build /tmp/dep.tgz && chmod -R a+rX "$d"
#   USER mayhem

# Build dependencies (SPEC §6.2 item 19). tensorrtx's CPU post-processing and .wts parser include
# NvInfer.h, which includes <cuda_runtime_api.h>; only HEADERS are needed (nothing links libnvinfer or
# libcudart). Apt has neither, so both are fetched once, pinned by sha256, into /opt/toolchains/deps:
#  - TensorRT 8.6.1 public headers (Apache-2.0, github.com/NVIDIA/TensorRT tag v8.6.1, commit a25ca8b)
#  - CUDA 12.4 runtime headers from NVIDIA's redist archives: cuda_cudart for cuda_runtime_api.h and
#    friends, and the include/crt directory of cuda_nvcc (cuda_runtime_api.h includes crt/host_defines.h).
# OpenCV core+imgproc come from apt.
USER root
RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
    apt-get update && apt-get install -yq --no-install-recommends \
        libopencv-core-dev libopencv-imgproc-dev ca-certificates curl xz-utils \
 && rm -rf /var/lib/apt/lists/*
ARG TRT_COMMIT=a25ca8bba2a164179046afc2f5d7f478e280f8c0
RUN set -eu; d=/opt/toolchains/deps/tensorrt-8.6.1; mkdir -p "$d/include"; cd "$d/include"; \
    for f in \
      35625a781b6fa2465e2a14cada7b438197fc70d72a39349216505f91887aa02f:NvInfer.h \
      4a92ae9bf8a7e57e23700edfa7096c69be5e8fafeee04f682688468f6de7cdc7:NvInferImpl.h \
      67a3c3957db99c210de9e0b9582d0c98ea6b46604f73b31e2df68796a8a409f1:NvInferLegacyDims.h \
      206aff01b3c8c58ea79a165d050f73aac39afa80e16f12f6dadacb8509cb139c:NvInferRuntimeBase.h \
      d5cc21785c6d186f94486a41dd682a56d2cc88be33cd8125008fccaa7dc5e7a0:NvInferRuntimeCommon.h \
      0882017e304be0079d5796445c77f438c508f8ad015cf029301bdb28196c6d35:NvInferRuntime.h \
      2d8b03055b7c18a6db1a22c9c49fafae83de729733245fadac989b23294f3f9a:NvInferRuntimePlugin.h \
      ee4b49491b03b087e6187995bfe23dc2b80beceec27a4ce089d649e661622368:NvInferVersion.h; do \
      sum="${f%%:*}"; name="${f#*:}"; \
      curl -fsSL -o "$name" "https://raw.githubusercontent.com/NVIDIA/TensorRT/${TRT_COMMIT}/include/${name}"; \
      echo "$sum  $name" | sha256sum -c -; \
    done; chmod -R a+rX "$d"
ARG CUDA_REDIST=https://developer.download.nvidia.com/compute/cuda/redist
RUN set -eu; d=/opt/toolchains/deps/cuda-12.4; mkdir -p "$d/src" "$d/include" /tmp/cuda; cd /tmp/cuda; \
    curl -fsSL -o cudart.txz "$CUDA_REDIST/cuda_cudart/linux-x86_64/cuda_cudart-linux-x86_64-12.4.127-archive.tar.xz"; \
    echo "0483bff9a36e7a44465db3cd42874f6f70f019297dcf803fbefcbf58d7448c8f  cudart.txz" | sha256sum -c -; \
    curl -fsSL -o nvcc.txz "$CUDA_REDIST/cuda_nvcc/linux-x86_64/cuda_nvcc-linux-x86_64-12.4.131-archive.tar.xz"; \
    echo "7ffba1ada0e4b8c17e451ac7a60d386aa2642ecd08d71202a0b100c98bd74681  nvcc.txz" | sha256sum -c -; \
    tar -xJf cudart.txz --strip-components=1 -C "$d/src" --wildcards '*/include/*' '*/LICENSE'; \
    tar -xJf nvcc.txz --strip-components=1 -C "$d/src" --wildcards '*/include/crt/*'; \
    cp -a "$d/src/include/." "$d/include/"; \
    cd / && rm -rf /tmp/cuda && chmod -R a+rX "$d"
USER mayhem

# Source enters from the build CONTEXT (the CI checkout): the FULL repo (incl. .git
# history) is copied to /mayhem as `mayhem`; build.sh builds in place.
USER mayhem
WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

# Anything a Dockerfile step materializes into the tree (downloaded fixtures, generated headers,
# vendored deps) MUST be committed or (re)created by build.sh: rlenv's patch grader runs
# `git clean -ffdX` before every graded build, so a gitignored, untracked file is gone by then and
# every honest patch scores zero (SPEC §6.2 item 16; verify-repo.sh checks it).
#
# OPTIONAL compile-cache pre-fill (SPEC §6.2 item 18). Bases minted with /opt/mayhem/ccache/prefill
# run the build under rlenv's pinned ccache, so the patch grader's first (otherwise cold) rebuild is
# warm — this is what keeps large C/C++ targets inside the build time limit. Older bases fall back to
# the plain build; a missing or stale pre-fill only costs a cold cache. Never enable ccache in
# build.sh or via ENV/PATH, and keep the compiler resolving by name (CC=clang) or nothing is cached.
RUN if [ -x /opt/mayhem/ccache/prefill ]; then /opt/mayhem/ccache/prefill bash mayhem/build.sh; \
    else bash mayhem/build.sh; fi

# Run the project's functional tests at build time IF the repo ships them (mayhem/test.sh is
# optional — omit it only when the repo has no tests meaningful for RL). A failing suite fails the
# image build, so the commit image is guaranteed to build AND pass its own tests.
RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh — repo ships no functional tests"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem
