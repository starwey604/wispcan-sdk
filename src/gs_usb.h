#pragma once
#include "usb_transport.h"
#include <map>
#include <mutex>
#include <optional>
#include <span>

namespace wispcan {
namespace gs {
enum Request : uint8_t {
  HostFormat = 0,
  BitTiming = 1,
  Mode = 2,
  BtConst = 4,
  DeviceConfig = 5,
  Timestamp = 6,
  Identify = 7,
  DataBitTiming = 10,
  BtConstExt = 11,
  GetState = 14
};
enum Feature : uint32_t {
  ListenOnly = 1,
  Loopback = 2,
  HwTimestamp = 16,
  Identification = 32,
  Fd = 256,
  ExtendedTiming = 1024,
  State = 8192
};
inline constexpr uint32_t rx_echo = 0xffffffffu;
struct gs_device_config {
  uint8_t reserved[3], icount;
  uint32_t sw_version, hw_version;
};
struct timing_limits {
  uint32_t tseg1_min, tseg1_max, tseg2_min, tseg2_max, sjw_max, brp_min,
      brp_max, brp_inc;
};
struct gs_device_bt_const {
  uint32_t feature, fclk_can;
  timing_limits nominal;
};
struct gs_device_bt_const_extended {
  gs_device_bt_const base;
  timing_limits data;
};
struct gs_device_bittiming {
  uint32_t prop_seg, phase_seg1, phase_seg2, sjw, brp;
};
struct gs_device_mode {
  uint32_t mode, flags;
};
struct gs_device_state {
  uint32_t state, rxerr, txerr;
};
struct gs_host_frame {
  CanFrame frame;
  uint32_t echo_id{rx_echo};
  bool timestamped{};
};
struct Timing {
  gs_device_bittiming wire;
  uint32_t actual_bitrate;
  double actual_sample_point{};
};
std::optional<Timing> calculate_bittiming(uint32_t clock, const timing_limits &,
                                          uint32_t bitrate,
                                          bool data_phase = false,
                                          double sample_point = 0.0);
std::vector<uint8_t> serialize(const gs_host_frame &);
std::optional<gs_host_frame> deserialize(std::span<const uint8_t>);
} // namespace gs
// One reader and concurrent writers. Serialize start/stop with the I/O
// lifetime.
class GsUsbClient {
public:
  explicit GsUsbClient(std::shared_ptr<IUsbDeviceHandle>);
  void start(BitrateConfig config = {});
  void stop();
  uint32_t timestamp();
  gs::gs_device_state state();
  void identify(bool on);
  const auto &config() const { return config_; }
  const auto &limits() const { return limits_; }
  uint32_t actual_nominal_bitrate() const { return actual_nominal_; }
  uint32_t actual_data_bitrate() const { return actual_data_; }
  double actual_nominal_sample_point() const { return actual_nominal_sp_; }
  double actual_data_sample_point() const { return actual_data_sp_; }
  int send(const CanFrame &, uint32_t timeout_ms = 50);
  int receive(CanFrame &, uint32_t timeout_ms = 100);
  void cancel_io() { handle_->cancel_io(); }

private:
  std::shared_ptr<IUsbDeviceHandle> handle_;
  gs::gs_device_config config_{};
  gs::gs_device_bt_const_extended limits_{};
  uint32_t actual_nominal_{}, actual_data_{}, flags_{}, next_echo_{};
  double actual_nominal_sp_{}, actual_data_sp_{};
  bool running_{};
  uint64_t last_stamp_{};
  std::mutex mutex_;
  std::map<uint32_t, CanFrame> pending_;
};
} // namespace wispcan
