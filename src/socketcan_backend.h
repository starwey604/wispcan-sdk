#pragma once
#include "usb_transport.h"
#include <mutex>
namespace wispcan {
struct ISocketCanBackend {
  virtual ~ISocketCanBackend() = default;
  virtual std::vector<AdapterInfo> enumerate() = 0;
  virtual bool open(const std::string &id, BitrateConfig) = 0;
  virtual void close() = 0;
  // Explicit OTA auto-stop only. Changing link state may require CAP_NET_ADMIN.
  virtual bool stop_channel() { return false; }
  virtual int send(const CanFrame &) = 0;
  virtual int receive(CanFrame &, uint32_t timeout_ms) = 0;
};
class SocketCanBackend final : public ISocketCanBackend {
public:
  ~SocketCanBackend() override;
  std::vector<AdapterInfo> enumerate() override;
  bool open(const std::string &, BitrateConfig) override;
  void close() override;
  bool stop_channel() override;
  int send(const CanFrame &) override;
  int receive(CanFrame &, uint32_t timeout_ms) override;

private:
  struct Socket;
  std::mutex mutex_;
  std::shared_ptr<Socket> socket_;
};
} // namespace wispcan
