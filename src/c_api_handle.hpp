#pragma once
#include "wispcan/device.hpp"
#include "wispcan/wispcan_c.h"
struct wisp_device {
  std::unique_ptr<wispcan::WispDevice> dev;
};
