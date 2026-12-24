#pragma once
#include "gs_usb.h"
#include "little_endian.h"
#include <bit>
namespace wispcan::gs {
static_assert(sizeof(gs_device_config) == 12 &&
              sizeof(gs_device_bt_const) == 40 &&
              sizeof(gs_device_bt_const_extended) == 72 &&
              sizeof(gs_device_bittiming) == 20 &&
              sizeof(gs_device_mode) == 8 && sizeof(gs_device_state) == 12);
// All control records are arrays of LE32 words except config's first four
// octets.
template <class T> auto encode(T value) {
  std::array<uint8_t, sizeof(T)> bytes{};
  auto words = std::bit_cast<std::array<uint32_t, sizeof(T) / 4>>(value);
  for (size_t i = 0; i < words.size(); ++i)
    le::put32(bytes.data() + 4 * i, words[i]);
  if constexpr (std::is_same_v<T, gs_device_config>) {
    bytes[0] = bytes[1] = bytes[2] = 0;
    bytes[3] = value.icount;
  }
  return bytes;
}
template <class T> T decode(const uint8_t *bytes) {
  std::array<uint32_t, sizeof(T) / 4> words{};
  for (size_t i = 0; i < words.size(); ++i)
    words[i] = le::u32(bytes + 4 * i);
  auto value = std::bit_cast<T>(words);
  if constexpr (std::is_same_v<T, gs_device_config>) {
    value.icount = bytes[3];
  }
  return value;
}
} // namespace wispcan::gs
