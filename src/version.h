#pragma once

#include <cstdint>

namespace wispcan {

inline constexpr std::uint16_t wisp_usb_vid = 0x2fe3;
inline constexpr std::uint16_t wisp_usb_pid = 0x0002;
inline constexpr std::uint8_t gs_usb_interface = 0;
inline constexpr std::uint8_t wisp_ctrl_interface = 1;

} // namespace wispcan
