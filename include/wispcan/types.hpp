#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace wispcan {
struct WispError : std::runtime_error {
  using std::runtime_error::runtime_error;
  explicit WispError(int code);
  int status{-1};
};
enum class FrameSource { Rx, HostTx, Error };
struct CanFrame {
  uint32_t id{};
  std::array<uint8_t, 64> data{};
  uint8_t len{};
  bool extended{}, rtr{}, fd{}, brs{}, esi{}, tx_echo{}, fifo1{};
  uint16_t tx_tag{};
  uint64_t timestamp_us{};
  int64_t host_timestamp_us{};
  bool error{};
  FrameSource source{};
};
constexpr uint8_t can_dlc_to_len(unsigned dlc) {
  constexpr uint8_t lens[]{0, 1,  2,  3,  4,  5,  6,  7,
                           8, 12, 16, 20, 24, 32, 48, 64};
  return dlc < 16 ? lens[dlc] : 0;
}
constexpr uint8_t can_len_to_dlc(unsigned len) {
  for (uint8_t i = 0; i < 15; ++i)
    if (len <= can_dlc_to_len(i))
      return i;
  return 15;
}
constexpr bool valid_tx(const CanFrame &f) {
  return !f.error && f.id <= (f.extended ? 0x1fffffffu : 0x7ffu) &&
         (f.fd ? !f.rtr && f.len <= 64 : !f.brs && !f.esi && f.len <= 8);
}
enum class TdcMode { Auto, Manual, Off };
struct BitTiming {
  uint32_t prop_seg, phase_seg1, phase_seg2, sjw, brp;
};
struct BitrateConfig {
  uint32_t nominal_bitrate{1000000}, data_bitrate{5000000};
  bool fd{true}, listen_only{}, loopback{};
  double nominal_sample_point{}, data_sample_point{};
  TdcMode tdc_mode{TdcMode::Auto};
  uint8_t tdco{}, tdcf{};
};
BitTiming compute_timing(uint32_t clock_hz, uint32_t bitrate,
                         double sample_point, bool data_phase);
enum class CanMode : uint32_t {
  Fd = 1,
  Loopback = 2,
  ListenOnly = 4,
  OneShot = 8,
  TxFifoOrder = 16,
  AutoRecover = 32,
  ErrEvents = 64
};
constexpr CanMode operator|(CanMode a, CanMode b) {
  return CanMode(uint32_t(a) | uint32_t(b));
}
struct StreamConfig {
  uint16_t flush_us{150}, max_batch_bytes{512};
  bool default_tx_echo{};
  uint16_t watchdog_ms{}, fifo1_flush_us{1000};
};
enum class FilterMode : uint8_t { Range, Dual, Mask, Disabled };
enum class FilterAction : uint8_t { Fifo0, Fifo1, Reject };
struct FilterRule {
  FilterMode mode{FilterMode::Range};
  FilterAction action{};
  uint32_t id1{}, id2{};
};
struct GlobalFilterPolicy {
  FilterAction standard{}, extended{};
  bool reject_standard_rtr{}, reject_extended_rtr{};
  uint8_t to_gfc_flags() const {
    return uint8_t(standard) | (uint8_t(extended) << 2) |
           (reject_standard_rtr << 4) | (reject_extended_rtr << 5);
  }
  static GlobalFilterPolicy from_gfc_flags(uint8_t v) {
    return {FilterAction(v & 3), FilterAction((v >> 2) & 3), bool(v & 16),
            bool(v & 32)};
  }
};
struct FilterTable {
  GlobalFilterPolicy policy;
  std::vector<FilterRule> standard, extended;
};
enum class TxStatus : uint8_t {
  Ok,
  QueueFull,
  Aborted,
  BusOff,
  OneShotLost,
  Stopped
};
struct TxAck {
  uint16_t tx_tag{};
  TxStatus status{};
  uint8_t orig_len{};
  uint64_t timestamp_us{};
};
struct BusEvent {
  uint8_t can_state{}, tec{}, rec{}, lec{}, dlec{}, event_flags{},
      rx_overrun_delta{}, tx_drop_delta{};
  uint64_t timestamp_us{};
};
struct SendBatchOptions {
  uint8_t expect_rx{};
  uint32_t expect_timeout_us{};
  bool flush_hint{};
};
struct BatchMeta {
  uint8_t frame_count{}, flags{}, batch_seq{};
  uint64_t base_ts_us{};
};
struct ClockSyncSample {
  uint32_t now_tim9_us{};
  uint16_t sof_fnr{};
  uint32_t sof_tim9_us{}, sof_count{};
  int64_t host_us{};
};
struct DeviceInfo {
  std::vector<uint8_t> uid;
  bool img_confirmed{};
  uint8_t active_slot{};
  uint64_t uptime_ms{};
  uint32_t timestamp_us{}, reset_count{};
  std::string alias;
};
struct SlotConfig {
  uint8_t slot{};
  CanFrame frame;
  uint32_t period_us{1000}, phase_us{};
  bool enabled{true}, failsafe{}, oneshot{};
};
struct SlotStatus {
  SlotConfig cfg;
  uint32_t tx_ok{}, tx_err{};
};
enum class SchedAction { Stop, Start, Clear };
struct OtaProgress {
  uint32_t bytes_written{}, total_bytes{};
};
enum class BackendKind { WispNative, GsUsb, SocketCan };
struct AdapterInfo {
  std::string id, display_name;
  BackendKind kind{};
  uint16_t vid{}, pid{};
  std::string serial;
  bool has_wisp_ext{}, supports_fd{};
  uint8_t wisp_ext_interface{}, in_endpoint{}, out_endpoint{};
  std::string alias;
};
struct DeviceStats {
  uint64_t batch_seq_gaps{}, rx_overflows{}, tx_acks{}, tx_fails{},
      bus_events{}, rx_frames{};
};
struct Capabilities {
  uint32_t caps_flags{};
  uint8_t fw_major{};
  uint8_t fw_minor{};
  uint8_t fw_patch{};
  uint8_t max_sched_slots{};
  uint8_t max_can_channels{};
  uint32_t can_core_clk_hz{};
  uint32_t timestamp_hz{};
  uint32_t pma_bytes{};
  uint32_t flash_slot_bytes{};
  uint32_t sram_bytes{};
  uint16_t max_ota_chunk_bytes{};
};
struct LinkDiag {
  uint8_t channel{};
  uint8_t can_state{};
  uint8_t tx_err_cnt{};
  uint8_t rx_err_cnt{};
  bool iso_en_active{};
  bool channel_started{};
  uint8_t sched_active_mask{};
  uint32_t sched_tx_ok{};
  uint32_t sched_tx_err{};
  uint32_t rx_overruns{};
  bool has_tdcv{};
  uint8_t tdcv{};
  bool has_lec{};
  uint8_t lec{};
  bool has_dlec{};
  uint8_t dlec{};
  bool has_tx_drops{};
  uint32_t tx_drops{};
};
struct ImageVersion {
  uint8_t major{};
  uint8_t minor{};
  uint16_t revision{};
  uint32_t build_num{};
};
struct OtaInfo {
  int32_t state{};
  uint8_t last_err{};
  bool img_confirmed{};
  uint8_t swap_type{};
  bool slot1_valid{};
  bool reboot_pending{};
  uint16_t max_chunk_bytes{};
  uint32_t max_image_bytes{};
  uint32_t erase_block_bytes{};
  uint32_t expected_size{};
  uint32_t bytes_written{};
  uint32_t expected_crc32{};
  uint32_t actual_crc32{};
  ImageVersion slot0_ver{};
  ImageVersion slot1_ver{};
  uint32_t slot1_img_size{};
};
} // namespace wispcan
