#pragma once
#include "batch_codec.hpp"
#include <functional>
#include <memory>
#include <optional>

namespace wispcan {
class WispExtClient;
// A reader must return within timeout_ms. read, send_batch and control RPCs
// may run concurrently; calls on each individual path are serialized.
class IBackend {
public:
  virtual ~IBackend() = default;
  virtual void configure(const BitrateConfig &) {}
  virtual void start(const BitrateConfig &, CanMode) = 0;
  virtual void stop() = 0;
  virtual void send_batch(std::span<const CanFrame>, const SendBatchOptions &,
                          size_t limit) = 0;
  virtual bool read(DecodedBatch &, unsigned timeout_ms) = 0;
  virtual WispExtClient *control() { return nullptr; }
  virtual uint64_t take_drops() { return 0; }
};
class WispDevice {
public:
  explicit WispDevice(std::unique_ptr<IBackend>);
  ~WispDevice();
  static std::vector<AdapterInfo> enumerate(bool probe_aliases = false);
  static std::unique_ptr<WispDevice> open(const std::string &id);
  static std::unique_ptr<WispDevice> open_by_alias(const std::string &);
  static std::unique_ptr<WispDevice> open_first(bool prefer_native = true);
  void configure(const BitrateConfig & = {});
  void start();
  void start(CanMode);
  void stop();
  void close();
  void recover();
  void abort_tx();
  void reset_stats();
  void send(const CanFrame &);
  void send_batch(std::span<const CanFrame>, const SendBatchOptions & = {});
  std::optional<CanFrame> receive(uint32_t timeout_us = 2000);
  std::vector<CanFrame> receive_batch(size_t max_frames = 63,
                                      uint32_t timeout_us = 2000);
  std::vector<CanFrame> exchange(std::span<const CanFrame>, uint8_t expect_rx,
                                 uint32_t timeout_us = 2000);
  void set_rx_callback(std::function<void(const CanFrame &)>);
  void set_tx_ack_callback(std::function<void(const TxAck &)>);
  void set_bus_event_callback(std::function<void(const BusEvent &)>);
  void set_stream_config(const StreamConfig &);
  void set_filters(const FilterTable &);
  void update_filter_range(bool extended, uint8_t offset,
                           std::span<const FilterRule>);
  FilterTable get_filters();
  ClockSyncSample get_clock_sync();
  ClockEstimator sync_clock(unsigned samples = 8);
  ClockEstimator clock_estimator() const;
  Capabilities capabilities();
  DeviceInfo device_info();
  LinkDiag link_diag();
  std::vector<uint8_t> echo(std::span<const uint8_t>);
  void identify(uint16_t ms);
  void set_alias(const std::string &);
  void configure_slot(const SlotConfig &);
  SlotStatus get_slot(uint8_t slot);
  void control_slots(SchedAction, uint8_t mask);
  OtaInfo ota_info();
  // Progress runs synchronously; it may query this device, but cannot change
  // its lifecycle or wait for another thread to perform device I/O.
  void ota_flash(std::span<const uint8_t> image, bool permanent = false,
                 std::function<void(OtaProgress)> progress = {});
  void ota_confirm();
  void reboot();
  DeviceStats stats() const;

private:
  struct State;
  std::unique_ptr<State> s;
};
} // namespace wispcan
