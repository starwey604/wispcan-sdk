#include "../src/c_api_handle.hpp"
#include "loop_backend.hpp"
extern "C" wisp_device_t *fixture_open() {
  try {
    return new wisp_device{
        std::make_unique<WispDevice>(std::make_unique<Loop>())};
  } catch (...) {
    return nullptr;
  }
}
