#pragma once
#include "usb_transport.h"
#include <wirelink/usb_ctrl.h>

namespace wispcan::detail {
template <class Pointer> struct WispControlIo {
  Pointer device;
  uint8_t consecutive_io_errors{};

  int transfer_result(int rc) {
    if (rc != IoError)
      consecutive_io_errors = 0;
    switch (rc) {
    case Disconnected:
    case Cancelled:
      return WL_USB_CTRL_DISCONNECTED;
    case Stall:
      return WL_USB_CTRL_STALL;
    case Timeout:
      return WL_USB_CTRL_TIMEOUT;
    case IoError:
      // Delegate ambiguous transfers to Wirelink's sequence-aware timeout path.
      if (device->is_open() && consecutive_io_errors < 3) {
        ++consecutive_io_errors;
        return WL_USB_CTRL_TIMEOUT;
      }
      return WL_USB_CTRL_IO_ERROR;
    default:
      return rc;
    }
  }
};
} // namespace wispcan::detail
