#include "astrial_usb.h"
#include "usb_read_queue.h"
#include "version.h"
#include "wispcan/batch_codec.hpp"
#include <astrial/usb/bulk_device.hpp>
#include <format>

namespace wispcan {
namespace usb = astrial::usb;

std::optional<AdapterInfo> parse_astrial_adapter(const usb::DeviceInfo &info) {
  const auto vid = info.vendor_id, pid = info.product_id;
  if (!((vid == wisp_usb_vid && (pid == wisp_usb_pid || pid == 3)) ||
        (vid == 0x1d50 && pid == 0x606f) ||
        (vid == 0x1209 && (pid == 0x2323 || pid == 0xca01))))
    return {};

  uint8_t in{}, out{}, ctrl{};
  for (const auto &iface : info.interfaces) {
    if (iface.alternate_setting)
      continue;
    if (vid == wisp_usb_vid && iface.interface_number == wisp_ctrl_interface &&
        is_wisp_interface(iface))
      ctrl = iface.interface_number;
    if (pid == 3 && iface.interface_number == 0 &&
        (iface.interface_class != 255 || iface.interface_subclass != 0x57 ||
         iface.interface_protocol != 0x4e))
      continue;
    if (iface.interface_number != gs_usb_interface)
      continue;
    for (const auto &ep : iface.endpoints) {
      if (ep.transfer_type != usb::TransferType::Bulk)
        continue;
      if (ep.direction == usb::EndpointDirection::In) {
        if (!in)
          in = ep.address;
      } else if (!out || ep.address == 0x02)
        out = ep.address;
    }
  }
  if (!in || !out || (pid == 3 && (!ctrl || in != 0x81 || out != 0x02)))
    return {};

  // Preserve Canopy's decimal IDs, including the no-path/no-serial fallback.
  auto id = std::format("usb://{}:{}/{}", vid, pid, info.bus_number);
  for (auto port : info.port_path)
    id += std::format(".{}", port);
  auto name = std::string(ctrl ? "WispCAN FD" : "gs_usb");
  if (!info.serial_number.empty()) {
    id += "/" + info.serial_number;
    name += " " + info.serial_number;
  } else if (info.port_path.empty())
    id += std::format("/{}", info.device_address);
  return AdapterInfo{std::move(id),
                     std::move(name),
                     pid == 3 ? BackendKind::WispNative : BackendKind::GsUsb,
                     vid,
                     pid,
                     info.serial_number,
                     bool(ctrl),
                     bool(ctrl),
                     ctrl,
                     in,
                     out,
                     {}};
}

namespace {
class Handle final : public IUsbDeviceHandle {
  UsbReadQueue rx_;
  std::once_flag closed_;
  const uint8_t in_, out_;
  bool native_;
  usb::BulkDevice device_;

public:
  Handle(usb::BulkDevice device, const AdapterInfo &d)
      : in_(d.in_endpoint), out_(d.out_endpoint),
        native_(d.kind == BackendKind::WispNative), device_(std::move(device)) {
  }
  ~Handle() override { close(); }

  bool start() {
    device_.on_disconnect(
        [this](const std::error_code &) { rx_.disconnect(); });
    auto result = device_.start_reads(
        {.buffer_size = 512},
        [this](const std::error_code &error, std::span<const uint8_t> bytes) {
          if (error)
            rx_.disconnect();
          else
            rx_.push(bytes);
        });
    return result && is_open();
  }
  bool is_open() const override { return rx_.is_open() && device_.is_open(); }
  uint8_t in_endpoint() const override { return in_; }
  uint8_t out_endpoint() const override { return out_; }
  uint64_t take_rx_drops() override { return rx_.take_drops(); }
  void cancel_io() override { rx_.cancel(); }
  void close() override {
    std::call_once(closed_, [this] {
      // Wake readers and release the queue lock before draining event-thread
      // callbacks.
      rx_.disconnect();
      (void)device_.stop_reads();
      device_.close();
    });
  }
  int bulk_in(uint8_t ep, uint8_t *data, int length,
              uint32_t timeout_ms) override {
    return ep == in_ ? rx_.read(data, length, timeout_ms) : int(Stall);
  }
  int bulk_out(uint8_t ep, const uint8_t *data, int length,
               uint32_t timeout_ms) override {
    if (ep != out_)
      return Stall;
    if (!data || length < 0)
      return IoError;
    if (!is_open())
      return Disconnected;
    auto result = device_.write(
        {data, size_t(length)}, std::chrono::milliseconds{timeout_ms},
        {.append_zero_length_packet = native_ && needs_zlp(length)});
    return result ? length : int(usb_error(result.error()));
  }
  int control_transfer(uint8_t type, uint8_t op, uint16_t value, uint16_t index,
                       uint8_t *data, uint16_t len,
                       uint32_t timeout_ms) override {
    if (!is_open())
      return Disconnected;
    return astrial_control(device_, {type, op, value, index}, data, len,
                           timeout_ms);
  }
};
} // namespace

std::vector<AdapterInfo> AstrialUsbTransport::enumerate() {
  std::vector<AdapterInfo> adapters;
  if (auto devices = usb::BulkDevice::list_devices())
    for (const auto &info : *devices)
      if (auto d = parse_astrial_adapter(info))
        adapters.push_back(std::move(*d));
  return adapters;
}
std::shared_ptr<IUsbDeviceHandle>
AstrialUsbTransport::open(const std::string &id) {
  auto devices = usb::BulkDevice::list_devices();
  if (!devices)
    return {};
  for (const auto &info : *devices) {
    auto d = parse_astrial_adapter(info);
    if (!d || d->id != id)
      continue;
    if (!unique_usb_selector(*devices, info))
      return {};
    auto builder = usb::BulkDevice::builder();
    builder.device(d->vid, d->pid)
        .serial_number(d->serial)
        .port_path(info.port_path)
        .interface_number(gs_usb_interface)
        .endpoints(d->in_endpoint, d->out_endpoint)
        .read_queue_depth(8)
        .auto_detach_kernel_driver(false)
        .auto_reconnect(false)
        .run_event_thread(true);
    if (d->wisp_ext_interface)
      builder.extra_interface(d->wisp_ext_interface);
    auto device = builder.open();
    if (!device)
      return {};
    auto handle = std::make_shared<Handle>(std::move(*device), *d);
    return handle->start() ? handle : nullptr;
  }
  return {};
}
} // namespace wispcan
