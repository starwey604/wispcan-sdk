#include "c_api_handle.hpp"
#include "wispcan/device.hpp"
#include "wispcan/wispcan_c.h"
#include <algorithm>
#include <cstdio>
using namespace wispcan;
namespace {
thread_local char error[512];
template <class F> int guard(F f) noexcept {
  try {
    f();
    error[0] = 0;
    return 0;
  } catch (const std::exception &e) {
    std::snprintf(error, sizeof error, "%s", e.what());
  } catch (...) {
    std::snprintf(error, sizeof error, "Unknown SDK error");
  }
  return -1;
}
void check(bool ok) {
  if (!ok)
    throw WispError("Invalid argument");
}
WispDevice &dev(wisp_device_t *h) {
  check(h && h->dev);
  return *h->dev;
}
template <class F> int open_handle(wisp_device_t **out, F f) {
  return guard([&] {
    check(out);
    *out = nullptr;
    *out = new wisp_device{f()};
  });
}
CanFrame unpack(const wisp_frame_t &x) {
  CanFrame f;
  f.id = x.id;
  f.len = x.len;
  f.extended = x.extended;
  f.fd = x.fd;
  f.brs = x.brs;
  f.esi = x.esi;
  f.tx_echo = x.tx_echo;
  f.tx_tag = x.tx_tag;
  f.rtr = x.rtr;
  f.fifo1 = x.fifo1;
  check(valid_tx(f));
  std::copy_n(x.data, f.len, f.data.begin());
  return f;
}
std::vector<CanFrame> unpack(const wisp_frame_t *p, size_t n) {
  check(!n || p);
  std::vector<CanFrame> v;
  v.reserve(n);
  for (size_t i = 0; i < n; ++i)
    v.push_back(unpack(p[i]));
  return v;
}
void pack(wisp_frame_t *out, const std::vector<CanFrame> &v, size_t *n) {
  for (auto &f : v) {
    *out = {f.id,
            {},
            f.len,
            f.extended,
            f.rtr,
            f.fd,
            f.brs,
            f.esi,
            f.tx_echo,
            f.fifo1,
            f.tx_tag,
            f.timestamp_us,
            f.host_timestamp_us};
    std::copy_n(f.data.begin(), f.len, out->data);
    ++out;
  }
  *n = v.size();
}
} // namespace
extern "C" {
wisp_bitrate_config_t wisp_default_bitrate_config() {
  BitrateConfig c;
  return {c.nominal_bitrate,
          c.data_bitrate,
          c.nominal_sample_point,
          c.data_sample_point,
          c.fd,
          uint8_t(c.tdc_mode),
          c.tdco,
          c.tdcf};
}
wisp_stream_config_t wisp_default_stream_config() {
  StreamConfig c;
  return {c.flush_us, c.max_batch_bytes, c.default_tx_echo, c.watchdog_ms,
          c.fifo1_flush_us};
}
int wisp_enumerate(int probe, wisp_adapter_callback_t cb, void *user) {
  return guard([&] {
    check(cb);
    for (auto &a : WispDevice::enumerate(probe)) {
      wisp_adapter_info_t info{
          a.id.c_str(), a.serial.c_str(), a.alias.c_str(), a.vid,
          a.pid,        uint8_t(a.kind),  a.has_wisp_ext,  a.supports_fd};
      cb(user, &info);
    }
  });
}
const char *wisp_last_error() { return error; }
int wisp_open(const char *id, wisp_device_t **o) {
  return open_handle(o, [&] {
    check(id);
    return WispDevice::open(id);
  });
}
int wisp_open_first(int native, wisp_device_t **o) {
  return open_handle(o, [&] { return WispDevice::open_first(native); });
}
int wisp_open_by_alias(const char *a, wisp_device_t **o) {
  return open_handle(o, [&] {
    check(a);
    return WispDevice::open_by_alias(a);
  });
}
void wisp_close(wisp_device_t *h) { delete h; }
int wisp_configure(wisp_device_t *h, const wisp_bitrate_config_t *c) {
  return guard([&] {
    check(c && c->tdc_mode < 3);
    dev(h).configure({c->nominal_bitrate, c->data_bitrate, bool(c->fd), false,
                      false, c->nominal_sample_point, c->data_sample_point,
                      TdcMode(c->tdc_mode), c->tdco, c->tdcf});
  });
}
int wisp_start(wisp_device_t *h, uint32_t m) {
  return guard([&] { dev(h).start(CanMode(m)); });
}
int wisp_stop(wisp_device_t *h) {
  return guard([&] { dev(h).stop(); });
}
int wisp_send(wisp_device_t *h, const wisp_frame_t *p) {
  return guard([&] {
    check(p);
    dev(h).send(unpack(*p));
  });
}
int wisp_send_batch(wisp_device_t *h, const wisp_frame_t *p, size_t n,
                    uint8_t rx, uint32_t us, int flush) {
  return guard([&] { dev(h).send_batch(unpack(p, n), {rx, us, bool(flush)}); });
}
int wisp_receive(wisp_device_t *h, wisp_frame_t *out, size_t cap, uint32_t us,
                 size_t *n) {
  return guard([&] {
    check(out && cap && n);
    pack(out, dev(h).receive_batch(cap, us), n);
  });
}
int wisp_exchange(wisp_device_t *h, const wisp_frame_t *p, size_t n, uint8_t rx,
                  uint32_t us, wisp_frame_t *out, size_t cap, size_t *count) {
  return guard([&] {
    check((out || !rx) && cap >= rx && count);
    pack(out, dev(h).exchange(unpack(p, n), rx, us), count);
  });
}
int wisp_set_stream_config(wisp_device_t *h, const wisp_stream_config_t *c) {
  return guard([&] {
    check(c);
    dev(h).set_stream_config({c->flush_us, c->max_batch_bytes,
                              bool(c->default_tx_echo), c->watchdog_ms,
                              c->fifo1_flush_us});
  });
}
int wisp_set_filters(wisp_device_t *h, uint8_t flags,
                     const wisp_filter_rule_t *a, size_t na,
                     const wisp_filter_rule_t *b, size_t nb) {
  return guard([&] {
    check((!na || a) && (!nb || b) && na <= 32 && nb <= 16);
    FilterTable t;
    t.policy = GlobalFilterPolicy::from_gfc_flags(flags);
    auto add = [](auto &dest, const auto *p, size_t n) {
      for (size_t i = 0; i < n; ++i) {
        check(p[i].mode < 4 && p[i].action < 3);
        dest.push_back({FilterMode(p[i].mode), FilterAction(p[i].action),
                        p[i].id1, p[i].id2});
      }
    };
    add(t.standard, a, na);
    add(t.extended, b, nb);
    dev(h).set_filters(t);
  });
}
int wisp_get_filters(wisp_device_t *h, uint8_t *flags, int ext,
                     wisp_filter_rule_t *out, size_t cap, size_t *count) {
  return guard([&] {
    check(flags && count);
    auto t = dev(h).get_filters();
    auto &v = ext ? t.extended : t.standard;
    *flags = t.policy.to_gfc_flags();
    *count = v.size();
    if (!out && !cap)
      return;
    check(out && cap >= v.size());
    for (auto &r : v)
      *out++ = {uint8_t(r.mode), uint8_t(r.action), r.id1, r.id2};
  });
}
int wisp_get_clock_sync(wisp_device_t *h, wisp_clock_sample_t *out) {
  return guard([&] {
    check(out);
    auto c = dev(h).get_clock_sync();
    *out = {c.now_tim9_us, c.sof_fnr, c.sof_tim9_us, c.sof_count, c.host_us};
  });
}
int wisp_sync_clock(wisp_device_t *h, unsigned n, double *ppm, double *rms) {
  return guard([&] {
    check(ppm && rms);
    auto c = dev(h).sync_clock(n);
    check(c.has_lock());
    *ppm = c.slope_ppm();
    *rms = c.rms_error_us();
  });
}
int wisp_identify(wisp_device_t *h, uint16_t ms) {
  return guard([&] { dev(h).identify(ms); });
}
int wisp_set_alias(wisp_device_t *h, const char *a) {
  return guard([&] {
    check(a);
    dev(h).set_alias(a);
  });
}
}
