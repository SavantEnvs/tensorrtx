// Harness-side stand-in for <opencv2/opencv.hpp>: the image installs only OpenCV's core and imgproc
// modules (all tensorrtx post-processing uses), while the umbrella header pulls in every module the
// distro built. Same API for the code under test; see mayhem/build.sh.
#pragma once
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
// The full umbrella header also pulls these in transitively; the tensorrtx sources rely on that.
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <cstring>
#include <limits>
#include <memory>
#include <iomanip>
