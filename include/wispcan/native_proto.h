/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdint.h>

#define WISP_BATCH_MAGIC_VER       0xA1U
#define WISP_BIN_RX_OVERFLOW       (1U << 0)
#define WISP_BIN_BUS_EVENT         (1U << 1)
#define WISP_BIN_EXPECT_MET        (1U << 2)
#define WISP_BOUT_FLUSH_HINT       (1U << 0)
#define WISP_ID_MASK               0x1FFFFFFFU
#define WISP_ID_ERR                (1U << 29)
#define WISP_ID_RTR                (1U << 30)
#define WISP_ID_IDE                (1U << 31)
#define WISP_FRM_FDF               (1U << 0)
#define WISP_FRM_BRS               (1U << 1)
#define WISP_FRM_ESI               (1U << 2)
#define WISP_FRM_TX_ECHO           (1U << 3)
#define WISP_FRM_TX_FAIL           (1U << 4)
#define WISP_FRM_FIFO1             (1U << 5)
#define WISP_BATCH_MAX_BYTES       512U
#define WISP_BATCH_MAX_FRAMES      63U
#define WISP_EVT_STATE_CHANGE      1U
#define WISP_EVT_RX_OVERRUN        2U
#define WISP_EVT_TX_DROP           4U
#define WISP_EVT_WATCHDOG_FAILSAFE 8U
enum {
	WISP_TX_STATUS_OK,
	WISP_TX_STATUS_QUEUE_FULL,
	WISP_TX_STATUS_ABORTED,
	WISP_TX_STATUS_BUS_OFF,
	WISP_TX_STATUS_ONE_SHOT_LOST,
	WISP_TX_STATUS_STOPPED
};
/* All multibyte fields are little endian. Natural offsets are the wire offsets. */
struct wisp_batch_hdr {
	uint8_t magic_ver, frame_count, batch_flags, seq_or_exp;
	uint32_t base_ts_us;
};
struct wisp_frame_hdr {
	uint32_t id_flags;
	uint16_t ts_or_tag;
	uint8_t len, flags;
};
struct wisp_tx_ack {
	uint16_t tx_tag;
	uint8_t tx_status, orig_len;
};
struct wisp_bus_event {
	uint8_t can_state, tec, rec, lec, dlec, event_flags, rx_overrun_delta, tx_drop_delta;
};
