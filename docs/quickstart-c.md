# C Quickstart

Enumerate adapters, open a handle, configure CAN FD, transfer frames, and inspect thread-local errors using the C11 ABI.

## Prerequisites

Install or build `wispcan-sdk` ([Installation](installation.md)), link against `wispcan`, and include `<wispcan/wispcan_c.h>`. Verify OS permissions in [Platform Setup](platform-setup.md).

## Return Status and Error Reporting

Every fallible C function returns `0` on success and `-1` on failure. Always check the return status before reading output parameters. On failure, call `wisp_last_error()` on the same thread to read a null-terminated diagnostic string. A subsequent successful call on that thread clears `wisp_last_error()`.

## Complete Example

```c
#include <stdio.h>
#include <wispcan/wispcan_c.h>

static void print_adapter(void *ctx, const wisp_adapter_info_t *info) {
  (void)ctx;
  /* Strings in info are borrowed only during this callback. */
  printf("%s kind=%u alias=%s fd=%u\n", info->id, info->kind, info->alias,
         info->supports_fd);
}

int main(void) {
  if (wisp_enumerate(/*probe_aliases=*/1, print_adapter, NULL) != 0) {
    fprintf(stderr, "enumerate failed: %s\n", wisp_last_error());
    return 1;
  }

  wisp_device_t *dev = NULL;
  /* Alternatives: wisp_open(id, &dev) or wisp_open_by_alias("bench", &dev) */
  if (wisp_open_first(/*prefer_native=*/1, &dev) != 0) {
    fprintf(stderr, "open failed: %s\n", wisp_last_error());
    return 1;
  }

  wisp_bitrate_config_t cfg = wisp_default_bitrate_config();
  if (wisp_configure(dev, &cfg) != 0) {
    fprintf(stderr, "configure failed: %s\n", wisp_last_error());
    wisp_close(dev);
    return 1;
  }

  if (wisp_start(dev, WISP_MODE_FD | WISP_MODE_LOOPBACK) != 0) {
    fprintf(stderr, "start failed: %s\n", wisp_last_error());
    wisp_close(dev);
    return 1;
  }

  wisp_frame_t tx = {.id = 0x201, .len = 8, .fd = 1, .brs = 1};
  tx.data[0] = 0xAA;

  if (wisp_send(dev, &tx) != 0) {
    fprintf(stderr, "send failed: %s\n", wisp_last_error());
    wisp_close(dev);
    return 1;
  }

  wisp_frame_t rx = {0};
  size_t received = 0;
  if (wisp_receive(dev, &rx, 1, /*timeout_us=*/2000, &received) != 0) {
    fprintf(stderr, "receive failed: %s\n", wisp_last_error());
    wisp_close(dev);
    return 1;
  }
  printf("Received %zu frame(s)\n", received);

  if (wisp_exchange(dev, &tx, 1, /*expect_rx=*/1, /*timeout_us=*/2000,
                    &rx, 1, &received) != 0) {
    fprintf(stderr, "exchange failed: %s\n", wisp_last_error());
    wisp_close(dev);
    return 1;
  }
  printf("Exchange returned %zu frame(s), first ID=0x%x\n", received, rx.id);

  wisp_stop(dev);
  wisp_close(dev); /* Safe to call with NULL. */
  return 0;
}
```

## Notes on Output Parameters and Buffers

- `wisp_receive()` requires `out != NULL`, `capacity > 0`, and `received != NULL`. On timeout, it returns `0` and sets `*received = 0`.
- `wisp_exchange()` requires `capacity >= expect_rx` and `received != NULL`. On timeout, it returns `0` and writes the partial count to `*received`.
- `wisp_get_filters()` supports a two-call pattern: pass `out = NULL` and `capacity = 0` to query `*count` and `*gfc` first, then allocate and call again.
- `wisp_close()` stops the device if needed and frees the opaque `wisp_device_t` handle. Passing `NULL` is a no-op.
