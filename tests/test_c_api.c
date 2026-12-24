#include <string.h>
#include <wispcan/native_proto.h>
#include <wispcan/wispcan_c.h>
_Static_assert(sizeof(struct wisp_frame_hdr) == 8, "wire layout");
_Static_assert(WISP_ABI_VERSION == 1, "ABI");
extern wisp_device_t *fixture_open(void);
int main(void) {
  wisp_device_t *dev = NULL;
  wisp_frame_t frame = {.id = 123, .fd = 1, .brs = 1, .len = 8};
  if (wisp_open(NULL, &dev) != -1 || dev || !strlen(wisp_last_error()))
    return 1;
  if (wisp_start(dev, WISP_MODE_FD) != -1 || wisp_send(dev, &frame) != -1)
    return 2;
  if (wisp_set_filters(dev, 0, NULL, 1, NULL, 0) != -1)
    return 3;
  if (wisp_exchange(dev, &frame, 1, 2, 100, &frame, 1, NULL) != -1)
    return 4;
  dev = fixture_open();
  size_t n = 0;
  wisp_frame_t rx = {0};
  wisp_bitrate_config_t cfg = wisp_default_bitrate_config();
  if (wisp_configure(dev, &cfg) || cfg.data_bitrate != 5000000)
    return 9;
  frame.data[7] = 42;
  frame.tx_tag = 0x1234;
  if (!dev || wisp_start(dev, WISP_MODE_FD) ||
      wisp_exchange(dev, &frame, 1, 1, 200000, &rx, 1, &n))
    return 5;
  if (n != 1 || rx.data[7] != 42 || rx.id != 123 || rx.tx_tag != 0x1234 ||
      !rx.brs)
    return 6;
  if (wisp_send(dev, &frame) || wisp_receive(dev, &rx, 1, 200000, &n) || n != 1)
    return 7;
  if (wisp_stop(dev))
    return 8;
  wisp_close(dev);
  wisp_close(NULL);
  return 0;
}
