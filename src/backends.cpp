#include "gs_usb.h"
#include "socketcan_backend.h"
#include "tx_batches.hpp"
#include "wisp_ext_client.h"
#include "wispcan/device.hpp"
#include <algorithm>
namespace wispcan {
namespace {
class UsbBackend : public IBackend {
protected:
  std::shared_ptr<IUsbDeviceHandle> usb;
  std::unique_ptr<WispExtClient> rpc;

public:
  explicit UsbBackend(const AdapterInfo &a)
      : usb(AstrialUsbTransport{}.open(a.id)) {
    if (!usb)
      throw WispError("Cannot claim " + a.id);
    if (a.has_wisp_ext)
      rpc = std::make_unique<WispExtClient>(usb, a.wisp_ext_interface);
  }
  WispExtClient *control() override { return rpc.get(); }
  uint64_t take_drops() override { return usb->take_rx_drops(); }
};
class WispNativeBackend final : public UsbBackend {

public:
  using UsbBackend::UsbBackend;
  void configure(const BitrateConfig &c) override {
    auto hz = rpc->get_capabilities().can_core_clk_hz;
    auto n =
        compute_timing(hz, c.nominal_bitrate,
                       c.nominal_sample_point == 0 ? (c.fd ? .875 : .75)
                                                   : c.nominal_sample_point,
                       false);
    auto d = c.fd
                 ? compute_timing(hz, c.data_bitrate, c.data_sample_point, true)
                 : BitTiming{};
    const can_set_timing_request_t timing{
        0, n.prop_seg, n.phase_seg1, n.phase_seg2, n.sjw, n.brp, c.fd,
        d.prop_seg, d.phase_seg1, d.phase_seg2, d.sjw, d.brp,
        can_tdc_mode_t(c.tdc_mode), c.tdco, c.tdcf};
    try {
      rpc->can_set_timing(timing);
    } catch (const WispError &e) {
      if (e.status != WISP_CAN_ACTIVE)
        throw;
      stop();
      rpc->can_set_timing(timing);
    }
  }
  void start(const BitrateConfig &, CanMode m) override {
    rpc->can_set_mode({0, true, uint32_t(m)});
  }
  void stop() override { rpc->can_set_mode({0, false, 0}); }
  void send_batch(std::span<const CanFrame> fs, const SendBatchOptions &opts,
                  size_t limit) override {
    detail::visit_tx_batches(fs, opts, limit, [&](std::span<const uint8_t> b) {
      if (usb->bulk_out(usb->out_endpoint(), b.data(), int(b.size()), 50) !=
          int(b.size()))
        throw WispError("Native bulk write failed");
    });
  }
  bool read(DecodedBatch &d, unsigned ms) override {
    uint8_t bytes[512];
    auto n = usb->bulk_in(usb->in_endpoint(), bytes, 512, ms);
    if (n == Timeout || n == 0)
      return false;
    TimestampUnwrapper unwrap; // Common receive path assigns the device epoch.
    if (n < 0 || n > 512 ||
        !decode_rx_batch({bytes, size_t(n)}, unwrap, nullptr, d))
      throw WispError("Invalid or interrupted native transfer");
    return true;
  }
};
template <class T> bool read_one(T &t, DecodedBatch &d, unsigned ms) {
  CanFrame f;
  int rc = t.receive(f, ms);
  if (rc == Timeout)
    return false;
  if (rc <= 0)
    throw WispError("CAN reader disconnected");
  if (f.source == FrameSource::HostTx) {
    d.acks.push_back({f.tx_tag, TxStatus::Ok, f.len, f.timestamp_us});
  } else if (!f.error)
    d.frames.push_back(f);
  return true;
}
BitrateConfig legacy_config(BitrateConfig c, CanMode m) {
  auto flags = uint32_t(m);
  if (flags & ~7u)
    throw WispError("Mode requires WispNative");
  c.fd = flags & 1;
  c.loopback = flags & 2;
  c.listen_only = flags & 4;
  return c;
}
class GsUsbBackend final : public UsbBackend {
  GsUsbClient client;

public:
  explicit GsUsbBackend(const AdapterInfo &a) : UsbBackend(a), client(usb) {}
  void start(const BitrateConfig &c, CanMode m) override {
    client.start(legacy_config(c, m));
  }
  void stop() override { client.stop(); }
  void send_batch(std::span<const CanFrame> fs, const SendBatchOptions &,
                  size_t) override {
    for (auto &f : fs)
      if (client.send(f) < 0)
        throw WispError("gs_usb TX failed");
  }
  bool read(DecodedBatch &d, unsigned ms) override {
    return read_one(client, d, ms);
  }
};
class SocketBackend final : public IBackend {
  SocketCanBackend socket;
  std::string id;

public:
  explicit SocketBackend(std::string i) : id(std::move(i)) {}
  void start(const BitrateConfig &c, CanMode m) override {
    if (!socket.open(id, legacy_config(c, m)))
      throw WispError("Cannot bind " + id);
  }
  void stop() override { socket.close(); }
  void send_batch(std::span<const CanFrame> fs, const SendBatchOptions &,
                  size_t) override {
    for (auto &f : fs)
      if (socket.send(f) < 0)
        throw WispError("SocketCAN TX failed");
  }
  bool read(DecodedBatch &d, unsigned ms) override {
    return read_one(socket, d, ms);
  }
};
std::unique_ptr<WispDevice> connect(const AdapterInfo &a) {
  std::unique_ptr<IBackend> b;
  switch (a.kind) {
  case BackendKind::WispNative:
    b = std::make_unique<WispNativeBackend>(a);
    break;
  case BackendKind::GsUsb:
    b = std::make_unique<GsUsbBackend>(a);
    break;
  case BackendKind::SocketCan:
    b = std::make_unique<SocketBackend>(a.id);
    break;
  }
  return std::make_unique<WispDevice>(std::move(b));
}
} // namespace
std::vector<AdapterInfo> WispDevice::enumerate(bool probe) {
  auto list = AstrialUsbTransport{}.enumerate();
  if (probe)
    for (auto &a : list)
      if (a.vid == 0x2fe3 && a.has_wisp_ext) {
        try {
          WispExtClient client(a.vid, a.pid, a.serial, a.wisp_ext_interface,
                               a.id);
          auto info = client.get_device_info();
          if (info.has_alias)
            a.alias.assign(info.alias.data, info.alias.length);
        } catch (const std::exception &) {
        }
      }
  for (auto &a : SocketCanBackend{}.enumerate())
    list.push_back(std::move(a));
  return list;
}
std::unique_ptr<WispDevice> WispDevice::open(const std::string &id) {
  for (auto &a : enumerate())
    if (a.id == id)
      return connect(a);
  throw WispError("Adapter not found: " + id);
}
std::unique_ptr<WispDevice>
WispDevice::open_by_alias(const std::string &alias) {
  if (alias.empty())
    throw WispError("Alias is empty");
  auto list = enumerate(true);
  const AdapterInfo *match = nullptr;
  for (auto &a : list)
    if (a.alias == alias) {
      if (match)
        throw WispError("Ambiguous alias");
      match = &a;
    }
  if (!match)
    throw WispError("Alias not found: " + alias);
  return connect(*match);
}
std::unique_ptr<WispDevice> WispDevice::open_first(bool native) {
  auto list = enumerate();
  auto rank = [&](const AdapterInfo &a) {
    if (a.kind == BackendKind::SocketCan)
      return 3;
    if (a.kind == BackendKind::WispNative)
      return native ? 0 : 2;
    return (a.vid == 0x2fe3 ? 0 : 1) + int(native);
  };
  std::ranges::stable_sort(list, {}, rank);
  std::string why = "No CAN adapters found";
  for (auto &a : list)
    try {
      return connect(a);
    } catch (const std::exception &e) {
      why = e.what();
    }
  throw WispError(why);
}
} // namespace wispcan
