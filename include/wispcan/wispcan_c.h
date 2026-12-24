/* SPDX-License-Identifier: Apache-2.0 */
#ifndef WISPCAN_C_H
#define WISPCAN_C_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define WISP_ABI_VERSION 1
enum wisp_mode_flag {
  WISP_MODE_FD = 1,
  WISP_MODE_LOOPBACK = 2,
  WISP_MODE_LISTEN_ONLY = 4,
  WISP_MODE_ONE_SHOT = 8,
  WISP_MODE_TX_FIFO_ORDER = 16,
  WISP_MODE_AUTO_RECOVER = 32,
  WISP_MODE_ERR_EVENTS = 64
};
enum wisp_filter_mode {
  WISP_FILTER_RANGE,
  WISP_FILTER_DUAL,
  WISP_FILTER_MASK,
  WISP_FILTER_DISABLED
};
enum wisp_filter_action {
  WISP_FILTER_FIFO0,
  WISP_FILTER_FIFO1,
  WISP_FILTER_REJECT
};
enum wisp_backend_kind {
  WISP_BACKEND_NATIVE,
  WISP_BACKEND_GS_USB,
  WISP_BACKEND_SOCKETCAN
};
typedef struct wisp_device wisp_device_t;
typedef struct {
  uint32_t id;
  uint8_t data[64], len, extended, rtr, fd, brs, esi, tx_echo, fifo1;
  uint16_t tx_tag;
  uint64_t timestamp_us;
  int64_t host_timestamp_us;
} wisp_frame_t;
typedef struct {
  uint32_t nominal_bitrate, data_bitrate;
  double nominal_sample_point, data_sample_point;
  uint8_t fd, tdc_mode, tdco, tdcf;
} wisp_bitrate_config_t;
typedef struct {
  uint16_t flush_us, max_batch_bytes;
  uint8_t default_tx_echo;
  uint16_t watchdog_ms, fifo1_flush_us;
} wisp_stream_config_t;
typedef struct {
  uint8_t mode, action;
  uint32_t id1, id2;
} wisp_filter_rule_t;
typedef struct {
  uint32_t now_tim9_us;
  uint16_t sof_fnr;
  uint32_t sof_tim9_us, sof_count;
  int64_t host_us;
} wisp_clock_sample_t;
/* Status: 0 success, -1 error. Diagnostic belongs to the calling thread.
   Receive/exchange write the number delivered (including zero on timeout). */
const char *wisp_last_error(void);
/* Descriptor strings are borrowed only for the duration of the callback. */
typedef struct {
  const char *id, *serial, *alias;
  uint16_t vid, pid;
  uint8_t kind, has_wisp_ext, supports_fd;
} wisp_adapter_info_t;
typedef void (*wisp_adapter_callback_t)(void *context,
                                        const wisp_adapter_info_t *);
int wisp_enumerate(int probe_aliases, wisp_adapter_callback_t callback,
                   void *context);
wisp_bitrate_config_t wisp_default_bitrate_config(void);
wisp_stream_config_t wisp_default_stream_config(void);
int wisp_open(const char *id, wisp_device_t **out);
int wisp_open_first(int prefer_native, wisp_device_t **out);
int wisp_open_by_alias(const char *alias, wisp_device_t **out);
void wisp_close(wisp_device_t *);
int wisp_configure(wisp_device_t *, const wisp_bitrate_config_t *);
int wisp_start(wisp_device_t *, uint32_t mode_flags);
int wisp_stop(wisp_device_t *);
int wisp_send(wisp_device_t *, const wisp_frame_t *);
int wisp_send_batch(wisp_device_t *, const wisp_frame_t *, size_t count,
                    uint8_t expect_rx, uint32_t expect_timeout_us,
                    int flush_hint);
int wisp_receive(wisp_device_t *, wisp_frame_t *out, size_t capacity,
                 uint32_t timeout_us, size_t *received);
int wisp_exchange(wisp_device_t *, const wisp_frame_t *, size_t count,
                  uint8_t expect_rx, uint32_t timeout_us, wisp_frame_t *out,
                  size_t capacity, size_t *received);
int wisp_set_stream_config(wisp_device_t *, const wisp_stream_config_t *);
int wisp_set_filters(wisp_device_t *, uint8_t gfc,
                     const wisp_filter_rule_t *standard, size_t nstd,
                     const wisp_filter_rule_t *extended, size_t next);
int wisp_get_filters(wisp_device_t *, uint8_t *gfc, int extended,
                     wisp_filter_rule_t *out, size_t capacity, size_t *count);
int wisp_get_clock_sync(wisp_device_t *, wisp_clock_sample_t *);
int wisp_sync_clock(wisp_device_t *, unsigned samples, double *slope_ppm,
                    double *rms_error_us);
int wisp_identify(wisp_device_t *, uint16_t ms);
int wisp_set_alias(wisp_device_t *, const char *alias);
#ifdef __cplusplus
}
#endif
#endif
