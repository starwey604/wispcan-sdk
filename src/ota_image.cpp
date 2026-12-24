#include "wispcan/ota_image.hpp"
#include "little_endian.h"
#include <stdexcept>

namespace wispcan {
uint32_t crc32_ieee(std::span<const uint8_t> bytes) {
  uint32_t crc = ~0u;
  for (auto b : bytes) {
    crc ^= b;
    for (int i = 0; i < 8; ++i)
      crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
  }
  return ~crc;
}
std::optional<ImageHeader> parse_mcuboot_header(std::span<const uint8_t> bytes,
                                                size_t total) {
  auto p = bytes.data();
  if (bytes.size() < 32 || bytes.size() > total || total > max_image_size ||
      le::u32(p) != mcuboot_magic)
    return {};
  auto header = le::u16(p + 8);
  auto body = le::u32(p + 12);
  if (header < 32 || !body || uint64_t(header) + body > total)
    return {};
  return ImageHeader{
      header, body, {p[20], p[21], le::u16(p + 22), le::u32(p + 24)}};
}
} // namespace wispcan
