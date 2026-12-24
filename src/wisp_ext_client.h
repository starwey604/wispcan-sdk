#pragma once
#include "wisp_control_io.h"
#include <span>
#include <stdexcept>
#include <wirelink/cpp/usb_ctrl.hpp>
#include <wisp_ext.h>

namespace astrial::usb {
class ControlDevice;
}

namespace wispcan {
class WispExtClient {
public:
  explicit WispExtClient(std::shared_ptr<IUsbDeviceHandle>,
                         int interface_number = 1);
  WispExtClient(uint16_t vid, uint16_t pid, const std::string &serial,
                int interface_number = 1, const std::string &id = {});
  ~WispExtClient();
  WispExtClient(const WispExtClient &) = delete;
  WispExtClient &operator=(const WispExtClient &) = delete;
  bool is_open() const { return session_.is_open(); }
  void close();
  capabilities_t get_capabilities();
  device_info_t get_device_info();
  link_diag_t get_link_diag(uint8_t channel = 0);
  std::vector<uint8_t> echo(std::span<const uint8_t>);
  void sched_set(const sched_set_request_t &);
  sched_slot_status_t sched_get(uint8_t slot);
  void sched_ctrl(sched_action_t action, uint8_t mask);
  ota_info_response_t ota_info();
  void ota_begin(uint32_t bytes, uint32_t crc, uint32_t flags = 0);
  void ota_write(uint32_t seq, std::span<const uint8_t>);
  void ota_finish(bool permanent = false);
  void ota_abort();
  void ota_confirm();
  void reboot(uint8_t mode = 0);

  can_set_timing_response_t can_set_timing(const can_set_timing_request_t &req);
  can_set_mode_response_t can_set_mode(const can_set_mode_request_t &req);
  can_control_response_t can_control(const can_control_request_t &req);
  stream_set_config_response_t
  stream_set_config(const stream_set_config_request_t &req);
  filter_set_response_t filter_set(const filter_set_request_t &req);
  filter_get_response_t filter_get(const filter_get_request_t &req);
  clock_sync_response_t get_clock_sync(const get_clock_sync_request_t &req);
  device_control_response_t device_control(const device_control_request_t &req);

private:
  template <class Req, class Res>
  using RpcFn = wl_err_t (*)(wisp_host_node_t *, const Req *, uint32_t, uint32_t,
                             void (*)(void *, wl_rpc_result_t, const Res *),
                             void *, wl_call_handle_t *);
  template <class Req, class Res>
  Res rpc(RpcFn<Req, Res> fn, const std::type_identity_t<Req> &req = {});
  void reconnect();

  int iface_{-1};
  // Wirelink holds a pointer to the active I/O state until session teardown.
  detail::WispControlIo<std::shared_ptr<IUsbDeviceHandle>> handle_;
  detail::WispControlIo<std::unique_ptr<astrial::usb::ControlDevice>> control_;
  wirelink::Session session_;
};
} // namespace wispcan
