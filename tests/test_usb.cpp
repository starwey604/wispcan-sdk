// Exercise descriptor matching and gs_usb requests without calling
// enumerate/open.
#include "astrial_usb.h"
#include "gs_wire.h"
#include "wisp_control_io.h"
#include <stdexcept>
using namespace wispcan;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw std::runtime_error(#x);                                            \
  } while (0)
namespace {
class FakeGs final : public IUsbDeviceHandle {
public:
  std::vector<uint8_t> packet;
  gs::gs_device_bittiming nominal{}, data{};
  uint32_t flags{};
  int control_transfer(uint8_t type, uint8_t op, uint16_t value, uint16_t index,
                       uint8_t *p, uint16_t size, uint32_t) override {
    CHECK(!value && !index);
    if (type == 0xc1) {
      std::fill_n(p, size, 0);
      if (op == gs::DeviceConfig) {
        CHECK(size == 12);
        return size;
      }
      CHECK(op == gs::BtConst || op == gs::BtConstExt);
      // Restrict BRP to 2,4,...; unlike the HC32 nominal defaults.
      uint32_t words[]{gs::ExtendedTiming | gs::Fd | gs::Loopback,
                       40000000,
                       2,
                       256,
                       2,
                       128,
                       128,
                       2,
                       512,
                       2,
                       1,
                       32,
                       1,
                       16,
                       16,
                       1,
                       32,
                       1};
      CHECK(size == (op == gs::BtConst ? 40 : 72));
      for (unsigned i = 0; i < size / 4; ++i)
        le::put32(p + 4 * i, words[i]);
    } else {
      CHECK(type == 0x41);
      switch (op) {
      case gs::HostFormat:
        CHECK(size == 4 && le::u32(p) == 0xbeef);
        break;
      case gs::BitTiming:
        nominal = gs::decode<gs::gs_device_bittiming>(p);
        break;
      case gs::DataBitTiming:
        data = gs::decode<gs::gs_device_bittiming>(p);
        break;
      case gs::Mode:
        flags = le::u32(p + 4);
        break;
      default:
        throw std::runtime_error("Unexpected control request");
      }
    }
    return size;
  }
  int bulk_out(uint8_t, const uint8_t *p, int n, uint32_t) override {
    packet.assign(p, p + n);
    return n;
  }
  int bulk_in(uint8_t, uint8_t *p, int n, uint32_t) override {
    CHECK(size_t(n) >= packet.size());
    std::copy(packet.begin(), packet.end(), p);
    return int(packet.size());
  }
  bool is_open() const override { return true; }
  void close() override {}
  void cancel_io() override {}
};
void test_ep0_results() {
  struct Device {
    bool open{true};
    bool is_open() const { return open; }
  } dev;
  detail::WispControlIo io{&dev};
  for (int success : {0, 23}) {
    for (int i = 0; i < 3; ++i)
      CHECK(io.transfer_result(IoError) == WL_USB_CTRL_TIMEOUT);
    CHECK(io.transfer_result(success) == success);
  }
  for (int i = 0; i < 3; ++i)
    CHECK(io.transfer_result(IoError) == WL_USB_CTRL_TIMEOUT);
  CHECK(io.transfer_result(IoError) == WL_USB_CTRL_IO_ERROR);
  CHECK(io.transfer_result(IoError) == WL_USB_CTRL_IO_ERROR);
  CHECK(io.transfer_result(Stall) == WL_USB_CTRL_STALL);
  CHECK(io.transfer_result(Timeout) == WL_USB_CTRL_TIMEOUT);
  CHECK(io.transfer_result(Disconnected) == WL_USB_CTRL_DISCONNECTED);
  CHECK(io.transfer_result(Cancelled) == WL_USB_CTRL_DISCONNECTED);
  dev.open = false;
  CHECK(io.transfer_result(IoError) == WL_USB_CTRL_IO_ERROR);
}
} // namespace
int main() {
  test_ep0_results();
  namespace usb = astrial::usb;
  usb::DeviceInfo d;
  d.vendor_id = 0x2fe3;
  d.product_id = 3;
  d.interfaces = {{0,
                   0,
                   255,
                   0x57,
                   0x4e,
                   {{0x81, usb::EndpointDirection::In},
                    {0x02, usb::EndpointDirection::Out}}},
                  {1, 0, 255, 0x57, 0x58, {}}};
  auto a = parse_astrial_adapter(d);
  CHECK(a && a->kind == BackendKind::WispNative && a->wisp_ext_interface == 1);
  d.interfaces[1].interface_protocol = 0x43;
  CHECK(parse_astrial_adapter(d));
  d.interfaces[0].interface_protocol = 0x4f;
  CHECK(!parse_astrial_adapter(d));
  d.product_id = 2;
  CHECK(parse_astrial_adapter(d)->kind == BackendKind::GsUsb);
  d.interfaces.pop_back();
  for (auto [vid, pid] :
       {std::pair{0x1d50, 0x606f}, {0x1209, 0x2323}, {0x1209, 0xca01}}) {
    d.vendor_id = vid;
    d.product_id = pid;
    auto gs = parse_astrial_adapter(d);
    CHECK(gs && !gs->has_wisp_ext);
  }
  auto h = std::make_shared<FakeGs>();
  GsUsbClient client(h);
  client.start();
  CHECK(h->flags == gs::Fd && h->nominal.brp % 2 == 0 &&
        client.actual_nominal_bitrate() == 1000000);
  CHECK(std::abs(client.actual_nominal_sample_point() - .875) <= .02501);
  CHECK(client.actual_data_sample_point() == .75 &&
        client.actual_data_bitrate() == 5000000);
  CanFrame f{.id = 0x123,
             .len = 9,
             .fd = true,
             .brs = true,
             .esi = true,
             .tx_tag = 42};
  f.data[8] = 0xab;
  CHECK(client.send(f) == 76 && h->packet[8] == 9 && h->packet[10] == 14 &&
        h->packet[20] == 0xab && h->packet[21] == 0);
  std::fill_n(h->packet.data() + 4, 8, 0);
  h->packet[10] = 2;
  CanFrame echo;
  CHECK(client.receive(echo) == 76 && echo.source == FrameSource::HostTx &&
        echo.id == 0x123 && echo.tx_tag == 42);
  client.start({.fd = false});
  CHECK(client.actual_nominal_sample_point() == .75 && h->flags == 0);
  client.stop();
}
