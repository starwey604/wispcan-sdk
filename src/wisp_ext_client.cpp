#include "wisp_ext_client.h"
#include "astrial_usb.h"
#include <astrial/usb/control_device.hpp>

namespace wispcan {
namespace {
const char *describe(int n) {
  constexpr const char *names[] = {"OK",
                                   "WISP_BAD_PARAM",
                                   "WISP_BAD_STATE",
                                   "WISP_BAD_SEQ",
                                   "WISP_BAD_HEADER",
                                   "WISP_CAN_ACTIVE",
                                   "WISP_FLASH_ERR",
                                   "WISP_CRC_MISMATCH",
                                   "WISP_BOOT_MARK_ERR",
                                   "WISP_BUSY",
                                   "WISP_NET_DOWN",
                                   "WISP_IO_ERR",
                                   "WISP_NOT_SUPPORTED",
                                   "WISP_ABORTED"};
  return n < 0               ? wl_err_str(n)
         : n <= WISP_ABORTED ? names[n]
                             : "Unknown Wisp status";
}
wl_err_t create(uint32_t instance, wl_transport_t *t, wl_node_t **out) {
  auto host = new (std::nothrow) wisp_host_node_t{};
  if (!host)
    return WL_ERR_NO_MEM;
  auto err = wisp_host_bind_instance(host, instance, t);
  if (err == WL_OK)
    *out = &host->node;
  else
    delete host;
  return err;
}
void destroy(wl_node_t *node) noexcept {
  delete reinterpret_cast<wisp_host_node_t *>(node);
}
using astrial::usb::ControlDevice;

template <class Pointer>
wirelink::Session injected(detail::WispControlIo<Pointer> &state, int iface) {
  using State = detail::WispControlIo<Pointer>;
  if (!state.device)
    throw WispError(WL_ERR_INVALID_ARG);
  wl_usb_ctrl_io_t io{
      &state,
      [](void *user, uint8_t type, uint8_t op, uint16_t val, uint16_t index,
         uint8_t *p, uint16_t len, uint32_t timeout) noexcept -> int {
        try {
          auto &state = *static_cast<State *>(user);
          auto &dev = *state.device;
          int rc;
          if constexpr (std::is_same_v<typename Pointer::element_type,
                                       ControlDevice>)
            rc = astrial_control(dev, {type, op, val, index}, p, len, timeout);
          else
            rc = dev.control_transfer(type, op, val, index, p, len, timeout);
          return state.transfer_result(rc);
        } catch (...) {
          return WL_USB_CTRL_IO_ERROR;
        }
      },
      nullptr};
  auto result = wirelink::connect_usb_ctrl({.interface_number = iface,
                                            .transfer_timeout_ms = 1000,
                                            .io = &io,
                                            .connect_timeout_ms = 1500},
                                           {create, destroy});
  if (!result)
    throw WispError(result.error().completion.status);
  return std::move(result).value();
}

wirelink::Session
connect_usb(detail::WispControlIo<std::unique_ptr<ControlDevice>> &control,
            uint16_t vid, uint16_t pid, const std::string &serial, int iface,
            const std::string &id, int &selected_iface) {
  if (iface < -1 || iface > 255 || serial.find('\0') != std::string::npos)
    throw WispError(WL_ERR_INVALID_ARG);
  // Preserve Wirelink's interface discovery and refusal to pick the first
  // ambiguous match.
  auto devices = ControlDevice::list_devices();
  if (!devices)
    throw WispError(WL_ERR_IO);
  const astrial::usb::DeviceInfo *selected = nullptr;
  uint8_t number{};
  for (const auto &d : *devices) {
    if (!id.empty()) {
      auto a = parse_astrial_adapter(d);
      if (!a || a->id != id)
        continue;
    }
    if ((vid && d.vendor_id != vid) || (pid && d.product_id != pid) ||
        (!serial.empty() && d.serial_number != serial))
      continue;
    for (const auto &i : d.interfaces) {
      if ((iface >= 0 && i.interface_number != iface) || !is_wisp_interface(i))
        continue;
      if (selected)
        throw WispError(WL_ERR_BUSY);
      selected = &d;
      number = i.interface_number;
    }
  }
  if (!selected)
    throw WispError(WL_ERR_NOT_FOUND);
  if (!unique_usb_selector(*devices, *selected))
    throw WispError(WL_ERR_BUSY);
  auto opened = ControlDevice::builder()
                    .device(selected->vendor_id, selected->product_id)
                    .serial_number(selected->serial_number)
                    .port_path(selected->port_path)
                    .interface_number(number)
                    .auto_detach_kernel_driver(false)
                    .auto_reconnect(false)
                    .open();
  if (!opened)
    throw WispError(opened.error() == astrial::usb::Error::InterfaceBusy
                        ? WL_ERR_BUSY
                        : WL_ERR_IO);
  control.device = std::make_unique<ControlDevice>(std::move(*opened));
  selected_iface = number;
  return injected(control, number);
}
} // namespace

// The Session owns admitted work, including the response buffer through
// terminal completion.
template <class Req, class Res>
Res WispExtClient::rpc(RpcFn<Req, Res> fn, const std::type_identity_t<Req> &req) {
  struct Call final : wirelink::detail::OperationState<Res> {
    decltype(fn) invoke;
    Req request;
    Res response{};
    wl_host_rpc_notify_fn notify{};
    void *context{};
    Res decode_response() override { return response; }
    wl_err_t submit(uint32_t now, uint32_t timeout, wl_host_rpc_notify_fn cb,
                    void *user, wl_call_handle_t *handle) noexcept override {
      notify = cb;
      context = user;
      return invoke(
          reinterpret_cast<wisp_host_node_t *>(this->endpoint), &request, now,
          timeout,
          [](void *ctx, wl_rpc_result_t r, const Res *data) {
            auto &call = *static_cast<Call *>(ctx);
            if (data)
              call.response = *data;
            call.notify(call.context, r);
          },
          this, handle);
    }
  };
  auto make_task = [&] {
    auto task = std::make_shared<Call>();
    task->invoke = fn;
    task->request = req;
    return task;
  };
  auto task = make_task();
  auto rc = session_.is_open() ? session_.submit(task, 3000)
                               : WL_ERR_NOT_CONNECTED;
  // Only an admission failure is safe to retry. Once admitted, a mutating
  // request may have taken effect even if its reply never arrives.
  if (rc == WL_ERR_NOT_CONNECTED || rc == WL_ERR_NOT_INITIALIZED) {
    reconnect();
    task = make_task();
    rc = session_.submit(task, 3000);
  }
  if (rc != WL_OK)
    throw WispError(rc);
  auto r = task->result();
  if (!r)
    throw WispError(r.error().completion.status);
  return r.value();
}

WispError::WispError(int n)
    : std::runtime_error(std::string(describe(n)) + " (" + std::to_string(n) +
                         ")"),
      status(n) {}
WispExtClient::WispExtClient(std::shared_ptr<IUsbDeviceHandle> h, int iface)
    : iface_(iface), handle_{std::move(h)}, session_(injected(handle_, iface_)) {}
WispExtClient::WispExtClient(uint16_t vid, uint16_t pid,
                             const std::string &serial, int iface,
                             const std::string &id)
    : session_(connect_usb(control_, vid, pid, serial, iface, id, iface_)) {}
WispExtClient::~WispExtClient() = default;
void WispExtClient::close() {
  session_.close();
  handle_.device.reset();
  control_.device.reset();
}

void WispExtClient::reconnect() {
  auto reopen = [this](auto &state) {
    if (!state.device || !state.device->is_open())
      throw WispError(WL_ERR_NOT_CONNECTED);
    session_.close();
    state.consecutive_io_errors = 0;
    session_ = injected(state, iface_);
  };
  if (handle_.device)
    reopen(handle_);
  else
    reopen(control_);
}

capabilities_t WispExtClient::get_capabilities() {
  return rpc(wisp_host_call_get_capabilities_ex);
}
device_info_t WispExtClient::get_device_info() {
  return rpc(wisp_host_call_get_device_info_ex);
}
link_diag_t WispExtClient::get_link_diag(uint8_t channel) {
  return rpc(wisp_host_call_get_link_diag_ex, {channel});
}
std::vector<uint8_t> WispExtClient::echo(std::span<const uint8_t> bytes) {
  echo_request_t req{};
  if (!echo_request_set_data(&req, bytes.data(), bytes.size()))
    throw WispError(WISP_BAD_PARAM);
  auto r = rpc(wisp_host_call_echo_ex, req);
  return {r.data.data, r.data.data + r.data.length};
}
void WispExtClient::sched_set(const sched_set_request_t &req) {
  rpc(wisp_host_call_sched_set_ex, req);
}
sched_slot_status_t WispExtClient::sched_get(uint8_t slot) {
  return rpc(wisp_host_call_sched_get_ex, {slot});
}
void WispExtClient::sched_ctrl(sched_action_t action, uint8_t mask) {
  rpc(wisp_host_call_sched_ctrl_ex, {action, mask});
}
ota_info_response_t WispExtClient::ota_info() {
  return rpc(wisp_host_call_ota_info_ex);
}
void WispExtClient::ota_begin(uint32_t bytes, uint32_t crc, uint32_t flags) {
  rpc(wisp_host_call_ota_begin_ex, {bytes, crc, flags});
}
void WispExtClient::ota_write(uint32_t seq, std::span<const uint8_t> bytes) {
  ota_write_request_t req{};
  req.seq = seq;
  if (!ota_write_request_set_data(&req, bytes.data(), bytes.size()))
    throw WispError(WISP_BAD_PARAM);
  rpc(wisp_host_call_ota_write_ex, req);
}
void WispExtClient::ota_finish(bool permanent) {
  rpc(wisp_host_call_ota_finish_ex, {permanent});
}
void WispExtClient::ota_abort() { rpc(wisp_host_call_ota_abort_ex); }
void WispExtClient::ota_confirm() {
  rpc(wisp_host_call_ota_confirm_ex);
}
void WispExtClient::reboot(uint8_t mode) {
  rpc(wisp_host_call_reboot_ex, {mode});
}
can_set_timing_response_t
WispExtClient::can_set_timing(const can_set_timing_request_t &req) {
  return rpc(wisp_host_call_can_set_timing_ex, req);
}
can_set_mode_response_t
WispExtClient::can_set_mode(const can_set_mode_request_t &req) {
  return rpc(wisp_host_call_can_set_mode_ex, req);
}
can_control_response_t
WispExtClient::can_control(const can_control_request_t &req) {
  return rpc(wisp_host_call_can_control_ex, req);
}
stream_set_config_response_t
WispExtClient::stream_set_config(const stream_set_config_request_t &req) {
  return rpc(wisp_host_call_stream_set_config_ex, req);
}
filter_set_response_t
WispExtClient::filter_set(const filter_set_request_t &req) {
  return rpc(wisp_host_call_filter_set_ex, req);
}
filter_get_response_t
WispExtClient::filter_get(const filter_get_request_t &req) {
  return rpc(wisp_host_call_filter_get_ex, req);
}
clock_sync_response_t
WispExtClient::get_clock_sync(const get_clock_sync_request_t &req) {
  return rpc(wisp_host_call_get_clock_sync_ex, req);
}
device_control_response_t
WispExtClient::device_control(const device_control_request_t &req) {
  return rpc(wisp_host_call_device_control_ex, req);
}
} // namespace wispcan
