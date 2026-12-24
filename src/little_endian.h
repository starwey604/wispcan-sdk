#pragma once
#include <cstdint>
namespace wispcan::le {
inline uint16_t u16(const uint8_t *p) { return p[0] | (p[1] << 8); }
inline uint32_t u32(const uint8_t *p) {
  return u16(p) | (uint32_t(u16(p + 2)) << 16);
}
inline void put16(uint8_t *p, uint16_t v) {
  p[0] = v;
  p[1] = v >> 8;
}
inline void put32(uint8_t *p, uint32_t v) {
  put16(p, v);
  put16(p + 2, v >> 16);
}
} // namespace wispcan::le
