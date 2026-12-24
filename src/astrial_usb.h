#pragma once
#include "usb_transport.h"
#include <algorithm>
#include <astrial/usb/types.hpp>
#include <optional>

namespace wispcan {
std::optional<AdapterInfo>
parse_astrial_adapter(const astrial::usb::DeviceInfo &);

inline bool is_wisp_interface(const astrial::usb::InterfaceInfo &iface) {
  return !iface.alternate_setting && iface.interface_class == 0xff &&
         iface.interface_subclass == 0x57 &&
         (iface.interface_protocol == 0x43 || iface.interface_protocol == 0x58);
}

// Astrial selectors lack a bus number and treat empty serial/path as wildcards.
inline bool
unique_usb_selector(std::span<const astrial::usb::DeviceInfo> devices,
                    const astrial::usb::DeviceInfo &target) {
  return std::ranges::count_if(devices, [&](const auto &d) {
           return d.vendor_id == target.vendor_id &&
                  d.product_id == target.product_id &&
                  (target.serial_number.empty() ||
                   d.serial_number == target.serial_number) &&
                  (target.port_path.empty() || d.port_path == target.port_path);
         }) == 1;
}

inline UsbError usb_error(std::error_code ec) {
  using astrial::usb::Error;
  if (ec == Error::TransferStalled)
    return Stall;
  if (ec == Error::TransferTimeout)
    return Timeout;
  if (ec == Error::TransferCancelled)
    return Cancelled;
  if (ec == Error::DeviceDisconnected || ec == Error::DeviceNotFound)
    return Disconnected;
  return IoError;
}

template <class Device>
int astrial_control(Device &device, astrial::usb::ControlSetup setup,
                    uint8_t *data, uint16_t len, uint32_t timeout_ms) {
  if (len && !data)
    return IoError;
  const std::chrono::milliseconds timeout{timeout_ms};
  auto result = (setup.request_type & 0x80)
                    ? device.control_transfer(
                          setup, std::span<uint8_t>{data, len}, timeout)
                    : device.control_transfer(
                          setup, std::span<const uint8_t>{data, len}, timeout);
  return result ? int(*result) : int(usb_error(result.error()));
}
} // namespace wispcan
