#pragma once
#include "types.hpp"
#include <optional>
#include <span>
#include <vector>
namespace wispcan {
inline constexpr uint32_t max_image_size = 88 * 1024,
                          mcuboot_magic = 0x96f3b83d;
struct ImageHeader {
  uint16_t hdr_size;
  uint32_t img_size;
  ImageVersion ih_ver;
};
uint32_t crc32_ieee(std::span<const uint8_t>);
std::optional<ImageHeader>
parse_mcuboot_header(std::span<const uint8_t> first_chunk, size_t total_bytes);
inline auto parse_mcuboot_image(std::span<const uint8_t> bytes) {
  return parse_mcuboot_header(bytes, bytes.size());
}
} // namespace wispcan
