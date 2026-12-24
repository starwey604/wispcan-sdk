#pragma once
#include "clock_sync.hpp"
#include "types.hpp"
#include <span>
namespace wispcan {
constexpr bool needs_zlp(size_t n) { return n && n < 512 && n % 64 == 0; }
struct EncodedBatch {
  std::vector<uint8_t> bytes;
};
struct DecodedBatch {
  BatchMeta meta;
  std::vector<CanFrame> frames;
  std::vector<TxAck> acks;
  std::vector<BusEvent> events;
};
std::vector<EncodedBatch> encode_tx_batches(std::span<const CanFrame>,
                                            const SendBatchOptions & = {},
                                            size_t max_batch_bytes = 512);
bool decode_rx_batch(std::span<const uint8_t>, TimestampUnwrapper &,
                     const ClockEstimator *, DecodedBatch &);
} // namespace wispcan
