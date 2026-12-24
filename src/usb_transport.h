#pragma once
#include "wispcan/types.hpp"
#include <memory>
#include <vector>

namespace wispcan {
enum UsbError : int {
  Stall = -1,
  Timeout = -2,
  Disconnected = -3,
  IoError = -4,
  Cancelled = -5
};
struct IUsbDeviceHandle {
  virtual ~IUsbDeviceHandle() = default;
  virtual int control_transfer(uint8_t bm_request_type, uint8_t b_request,
                               uint16_t w_value, uint16_t w_index,
                               uint8_t *data, uint16_t length,
                               uint32_t timeout_ms) = 0;
  virtual int bulk_out(uint8_t endpoint, const uint8_t *data, int length,
                       uint32_t timeout_ms) = 0;
  virtual int bulk_in(uint8_t endpoint, uint8_t *data, int max_length,
                      uint32_t timeout_ms) = 0;
  virtual uint64_t take_rx_drops() { return 0; }
  virtual void cancel_io() = 0;
  virtual void close() = 0;
  virtual bool is_open() const = 0;
  virtual uint8_t in_endpoint() const { return 0x81; }
  virtual uint8_t out_endpoint() const { return 0x02; }
};
struct IUsbTransport {
  virtual ~IUsbTransport() = default;
  virtual std::vector<AdapterInfo> enumerate() = 0;
  virtual std::shared_ptr<IUsbDeviceHandle> open(const std::string &id) = 0;
};
class AstrialUsbTransport final : public IUsbTransport {
public:
  std::vector<AdapterInfo> enumerate() override;
  std::shared_ptr<IUsbDeviceHandle> open(const std::string &) override;
};
} // namespace wispcan
