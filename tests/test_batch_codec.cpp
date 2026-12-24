#include "wispcan/batch_codec.hpp"
#include "wispcan/native_proto.h"
#include "wispcan/ota_image.hpp"
#include <stdexcept>
using namespace wispcan;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw std::runtime_error(#x);                                            \
  } while (0)
int main() {
  static_assert(sizeof(wisp_batch_hdr) == 8 && sizeof(wisp_frame_hdr) == 8 &&
                sizeof(wisp_tx_ack) == 4 && sizeof(wisp_bus_event) == 8);
  CHECK(!needs_zlp(0) && !needs_zlp(63) && needs_zlp(64) && needs_zlp(448) &&
        !needs_zlp(512));
  CanFrame f{.id = 0x123,
             .len = 5,
             .fd = true,
             .brs = true,
             .tx_echo = true,
             .tx_tag = 0x4321};
  for (int i = 0; i < 5; ++i)
    f.data[i] = uint8_t(i + 1);
  auto v = encode_tx_batches({&f, 1}, {3, 2000, true});
  CHECK(v[0].bytes == std::vector<uint8_t>({0xa1, 1, 1, 3, 0xd0, 7,    0, 0,
                                            0x23, 1, 0, 0, 0x21, 0x43, 5, 11,
                                            1,    2, 3, 4, 5,    0,    0, 0}));
  f.len = 64;
  auto bs = encode_tx_batches(std::vector<CanFrame>(8, f), {8, 256, true});
  CHECK(bs.size() == 2 && bs[0].bytes.size() == 512 && bs[0].bytes[1] == 7 &&
        bs[0].bytes[2] == 0 && bs[0].bytes[3] == 0 && bs[0].bytes[4] == 0 &&
        bs[1].bytes[3] == 8 && bs[1].bytes[5] == 1);
  auto empty = encode_tx_batches(std::vector<CanFrame>(64));
  CHECK(empty.size() == 2 && empty[0].bytes.size() == 512 &&
        empty[0].bytes[1] == 63);
  CanFrame r{.id = 0x7ff, .len = 8, .rtr = true};
  CHECK(encode_tx_batches({&r, 1})[0].bytes.size() == 16);
  auto rejects = [](CanFrame bad) {
    try {
      encode_tx_batches({&bad, 1});
      return false;
    } catch (const WispError &) {
      return true;
    }
  };
  r.fd = true;
  CHECK(rejects(r));
  r = {.id = 2048};
  CHECK(rejects(r));
  r = {.len = 9};
  CHECK(rejects(r));
  r = {.esi = true};
  CHECK(rejects(r));
  r = {.fifo1 = true};
  CHECK(rejects(r));
  std::vector<uint8_t> bytes{
      0xa1, 4, 7, 254, 0xfe, 0xff, 0xff, 0xff, 0x21, 0x43, 0x65, 0x81,
      0,    0, 2, 39,  0xab, 0xcd, 0,    0,    0,    0,    0,    0,
      2,    0, 4, 8,   0xef, 0xbe, 0,    64,   0,    0,    0,    0,
      3,    0, 4, 16,  0x11, 0x22, 3,    8,    1,    0,    0,    0x20,
      4,    0, 8, 0,   3,    4,    5,    6,    7,    1,    2,    9};
  TimestampUnwrapper u;
  ClockEstimator c;
  c.add_sample(0, 1000);
  c.add_sample(1000, 2000);
  DecodedBatch out;
  CHECK(decode_rx_batch(bytes, u, &c, out));
  CHECK(out.meta.batch_seq == 254 && out.frames.size() == 1 &&
        out.acks.size() == 2);
  auto rx = out.frames[0];
  CHECK(rx.id == 0x1654321 && rx.extended && rx.fifo1 && rx.fd && rx.esi &&
        rx.brs && rx.data[1] == 0xcd &&
        rx.host_timestamp_us == 0xfffffffeLL + 1000);
  CHECK(out.acks[0].tx_tag == 0xbeef &&
        out.acks[0].timestamp_us == 0x100000000ULL &&
        out.acks[1].status == TxStatus::BusOff);
  CHECK(out.events.size() == 1 && out.events[0].tx_drop_delta == 9);
  bytes.pop_back();
  CHECK(!decode_rx_batch(bytes, u, nullptr, out));
  CHECK(out.acks.size() == 2);
  std::vector<uint8_t> bin(40);
  bin[0] = 0x3d;
  bin[1] = 0xb8;
  bin[2] = 0xf3;
  bin[3] = 0x96;
  bin[8] = 32;
  bin[12] = 8;
  bin[20] = 7;
  CHECK(parse_mcuboot_image(bin)->ih_ver.major == 7);
  bin[12] = 9;
  CHECK(!parse_mcuboot_image(bin));
  const uint8_t digits[] = "123456789";
  CHECK(crc32_ieee({digits, 9}) == 0xcbf43926u);
}
