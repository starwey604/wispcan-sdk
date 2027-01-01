#include "wispcan/device.hpp"
#include "little_endian.h"
#include "wisp_ext_client.h"
#include "wispcan/ota_image.hpp"
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <exception>
#include <mutex>
#include <shared_mutex>
#include <thread>
#include <type_traits>
namespace wispcan {
using namespace std::chrono;
namespace {
int64_t now_us() {
  return duration_cast<microseconds>(steady_clock::now().time_since_epoch())
      .count();
}
} // namespace
struct WispDevice::State {
  std::unique_ptr<IBackend> backend;
  // Lock order: exchanges (exchange only), lifecycle, io or tx_mu, then mu.
  // Exclusive lifecycle ownership excludes both endpoint paths.
  std::shared_mutex lifecycle;
  std::recursive_mutex io;
  std::mutex tx_mu;
  std::mutex mu, exchanges;
  std::condition_variable cv;
  std::deque<CanFrame> queue;
  bool running{}, configured{};
  std::exception_ptr failure;
  BitrateConfig config;
  StreamConfig stream;
  DeviceStats stats;
  TimestampUnwrapper timeline;
  ClockEstimator clock;
  std::optional<uint8_t> seq;
  std::vector<CanFrame> *replies{};
  size_t wanted{};
  steady_clock::time_point reply_deadline;
  std::function<void(const CanFrame &)> rx;
  std::function<void(const TxAck &)> ack;
  std::function<void(const BusEvent &)> event;
  std::atomic<bool> stop_requested{};
  std::thread worker;
  ~State() {
    if (worker.joinable()) {
      stop_requested.store(true, std::memory_order_relaxed);
      worker.join();
    }
  }
  // A synchronous OTA progress callback already owns lifecycle exclusively.
  // Let it query the device, but never restart or close the backend mid-flash.
  struct FlashCallback {
    inline static thread_local FlashCallback *current{};
    const State *device;
    FlashCallback *previous{current};
    explicit FlashCallback(const State *s) : device(s) { current = this; }
    ~FlashCallback() { current = previous; }
  };
  bool in_flash_callback() const {
    for (auto *c = FlashCallback::current; c; c = c->previous)
      if (c->device == this)
        return true;
    return false;
  }

  inline static thread_local State *reader_device{};
  using Shared = std::shared_lock<std::shared_mutex>;
  using Exclusive = std::unique_lock<std::shared_mutex>;
  template <class Lock> Lock lock_lifecycle() {
    if (in_flash_callback()) {
      if constexpr (std::is_same_v<Lock, Shared>)
        return {}; // Borrow the enclosing OTA lock.
      throw WispError("Cannot change lifecycle from OTA progress callback");
    }
    // stop/close can hold lifecycle while joining this reader. Never have a
    // reader callback wait for a competing lifecycle transition.
    if (reader_device == this) {
      Lock lock(lifecycle, std::try_to_lock);
      if (!lock)
        throw WispError("Device busy during reader callback");
      return lock;
    }
    return Lock(lifecycle);
  }
  std::lock_guard<std::mutex> lock_exchange() {
    if (in_flash_callback())
      throw WispError("CAN not started");
    if (reader_device == this) {
      // The current exchange may itself be waiting for lifecycle or for RX.
      if (!exchanges.try_lock())
        throw WispError("Exchange busy during reader callback");
      return {exchanges, std::adopt_lock};
    }
    return std::lock_guard(exchanges);
  }

  void configure_locked(const BitrateConfig &);
  void start_locked(CanMode);
  void stop_locked();
  void send_batch_locked(std::span<const CanFrame>, const SendBatchOptions &);
  WispExtClient &rpc() {
    if (!backend || !backend->control())
      throw WispError("No Wisp control interface");
    return *backend->control();
  }
  void reader() noexcept {
    reader_device = this;
    try {
      while (!stop_requested.load(std::memory_order_relaxed)) {
        DecodedBatch b;
        if (!backend->read(b, 10))
          continue;
        decltype(rx) r;
        decltype(ack) a;
        decltype(event) e;
        {
          std::lock_guard guard(mu);
          stats.rx_overflows += backend->take_drops();
          if (b.meta.frame_count) {
            if (seq)
              stats.batch_seq_gaps += uint8_t(b.meta.batch_seq - *seq - 1);
            seq = b.meta.batch_seq;
            stats.rx_overflows += b.meta.flags & 1;
            auto base = timeline.timestamp(uint32_t(b.meta.base_ts_us));
            auto rebase = [&](auto &records) {
              for (auto &v : records)
                v.timestamp_us = base + (v.timestamp_us - b.meta.base_ts_us);
            };
            rebase(b.frames);
            rebase(b.acks);
            rebase(b.events);
          }
          for (auto &f : b.frames) {
            if (!b.meta.frame_count && !f.host_timestamp_us)
              f.timestamp_us = timeline.timestamp(uint32_t(f.timestamp_us));
            if (!f.host_timestamp_us && clock.has_lock())
              f.host_timestamp_us = clock.device_to_host_us(f.timestamp_us);
            if (replies && replies->size() < wanted &&
                steady_clock::now() <= reply_deadline)
              replies->push_back(f);
            else {
              if (queue.size() == 8192) {
                queue.pop_front();
                ++stats.rx_overflows;
              }
              queue.push_back(f);
            }
          }
          stats.rx_frames += b.frames.size();
          stats.bus_events += b.events.size();
          for (auto &ack : b.acks) {
            if (ack.status == TxStatus::Ok)
              ++stats.tx_acks;
            else
              ++stats.tx_fails;
          }
          r = rx;
          a = ack;
          e = event;
        }
        cv.notify_all();
        if (r)
          for (auto &f : b.frames)
            r(f);
        if (a)
          for (auto &v : b.acks)
            a(v);
        if (e)
          for (auto &v : b.events)
            e(v);
      }
    } catch (...) {
      std::lock_guard guard(mu);
      failure = std::current_exception();
      cv.notify_all();
    }
  }
};
WispDevice::WispDevice(std::unique_ptr<IBackend> b)
    : s(std::make_unique<State>()) {
  if (!b)
    throw WispError("Missing backend");
  s->backend = std::move(b);
}
WispDevice::~WispDevice() {
  try {
    close();
  } catch (...) {
  }
}
void WispDevice::State::configure_locked(const BitrateConfig &c) {
  if (!backend || running)
    throw WispError("Configure a stopped device");
  backend->configure(c);
  config = c;
  configured = true;
}
void WispDevice::State::start_locked(CanMode m) {
  if (!backend || running)
    throw WispError("Device closed or already started");
  if (!configured)
    configure_locked(config);
  if (bool(uint32_t(m) & 1) != config.fd)
    throw WispError("FD mode must agree with configured timing");
  backend->start(config, m);
  {
    std::lock_guard l(mu);
    running = true;
    queue.clear();
    failure = {};
    seq.reset();
  }
  try {
    stop_requested.store(false, std::memory_order_relaxed);
    worker = std::thread([this] { reader(); });
  } catch (...) {
    stop_locked();
    throw;
  }
}
void WispDevice::State::stop_locked() {
  if (!running) {
    if (backend && backend->control())
      backend->stop();
    return;
  }
  if (worker.get_id() == std::this_thread::get_id())
    throw WispError("Cannot stop on reader thread");
  if (worker.joinable()) {
    stop_requested.store(true, std::memory_order_relaxed);
    worker.join();
  }
  {
    std::lock_guard l(mu);
    running = false;
    replies = nullptr;
  }
  cv.notify_all();
  backend->stop();
}
void WispDevice::State::send_batch_locked(
    std::span<const CanFrame> f, const SendBatchOptions &o) {
  if (!running)
    throw WispError("CAN not started");
  {
    std::lock_guard l(mu);
    if (failure)
      std::rethrow_exception(failure);
  }
  if (o.expect_rx > 63)
    throw WispError("expect_rx exceeds 63");
  backend->send_batch(f, o, stream.max_batch_bytes);
}
void WispDevice::configure(const BitrateConfig &c) {
  auto lock = s->lock_lifecycle<State::Exclusive>();
  s->configure_locked(c);
}
void WispDevice::start() {
  auto lock = s->lock_lifecycle<State::Exclusive>();
  auto &c = s->config;
  s->start_locked(CanMode(c.fd | (c.loopback << 1) | (c.listen_only << 2)));
}
void WispDevice::start(CanMode m) {
  auto lock = s->lock_lifecycle<State::Exclusive>();
  s->start_locked(m);
}
void WispDevice::stop() {
  auto lock = s->lock_lifecycle<State::Exclusive>();
  s->stop_locked();
}
void WispDevice::close() {
  auto lock = s->lock_lifecycle<State::Exclusive>();
  if (s->running)
    s->stop_locked();
  s->backend.reset();
}
void WispDevice::send(const CanFrame &f) { send_batch({&f, 1}); }
void WispDevice::send_batch(std::span<const CanFrame> f,
                            const SendBatchOptions &o) {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard tx(s->tx_mu);
  s->send_batch_locked(f, o);
}
std::vector<CanFrame> WispDevice::exchange(std::span<const CanFrame> f,
                                           uint8_t n, uint32_t us) {
  auto exchange = s->lock_exchange();
  if (n > 63 || f.empty())
    throw WispError("Invalid exchange");
  std::vector<CanFrame> result;
  result.reserve(n);
  steady_clock::time_point deadline;
  {
    auto lock = s->lock_lifecycle<State::Shared>();
    std::lock_guard tx(s->tx_mu);
    deadline = steady_clock::now() + microseconds(us);
    {
      std::lock_guard g(s->mu);
      s->replies = &result;
      s->wanted = n;
      s->reply_deadline = deadline;
    }
    try {
      s->send_batch_locked(f, {n, us, false});
    } catch (...) {
      // Disarm before another sender can put new replies on the wire.
      std::lock_guard g(s->mu);
      s->replies = nullptr;
      throw;
    }
  }
  std::unique_lock g(s->mu);
  try {
    s->cv.wait_until(g, deadline, [&] {
      return result.size() == n || !s->replies || s->failure;
    });
  } catch (...) {
    s->replies = nullptr;
    throw;
  }
  s->replies = nullptr;
  if (s->failure)
    std::rethrow_exception(s->failure);
  return result;
}
std::vector<CanFrame> WispDevice::receive_batch(size_t max, uint32_t us) {
  std::unique_lock g(s->mu);
  s->cv.wait_for(g, microseconds(us), [&] {
    return !s->queue.empty() || !s->running || s->failure;
  });
  if (s->failure)
    std::rethrow_exception(s->failure);
  auto n = std::min(max, s->queue.size());
  auto end = s->queue.begin() + n;
  std::vector<CanFrame> v(s->queue.begin(), end);
  s->queue.erase(s->queue.begin(), end);
  return v;
}
std::optional<CanFrame> WispDevice::receive(uint32_t us) {
  auto v = receive_batch(1, us);
  if (v.empty())
    return {};
  return v[0];
}
void WispDevice::set_rx_callback(std::function<void(const CanFrame &)> cb) {
  std::lock_guard g(s->mu);
  s->rx = std::move(cb);
}
void WispDevice::set_tx_ack_callback(std::function<void(const TxAck &)> cb) {
  std::lock_guard g(s->mu);
  s->ack = std::move(cb);
}
void WispDevice::set_bus_event_callback(
    std::function<void(const BusEvent &)> cb) {
  std::lock_guard g(s->mu);
  s->event = std::move(cb);
}
DeviceStats WispDevice::stats() const {
  std::lock_guard g(s->mu);
  return s->stats;
}
void WispDevice::reset_stats() {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  s->rpc().can_control({0, WISP_CAN_CTRL_RESET_STATS});
  std::lock_guard l(s->mu);
  s->stats = {};
}
void WispDevice::recover() {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  s->rpc().can_control({0, WISP_CAN_CTRL_RECOVER});
}
void WispDevice::abort_tx() {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  s->rpc().can_control({0, WISP_CAN_CTRL_ABORT_TX});
}
Capabilities WispDevice::capabilities() {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  return std::bit_cast<Capabilities>(s->rpc().get_capabilities());
}
LinkDiag WispDevice::link_diag() {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  return std::bit_cast<LinkDiag>(s->rpc().get_link_diag());
}
DeviceInfo WispDevice::device_info() {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  auto d = s->rpc().get_device_info();
  return {{d.uid.data, d.uid.data + d.uid.length},
          d.img_confirmed,
          d.active_slot,
          d.uptime_ms,
          d.timestamp_us,
          d.reset_count,
          d.has_alias ? std::string(d.alias.data, d.alias.length) : ""};
}
std::vector<uint8_t> WispDevice::echo(std::span<const uint8_t> b) {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  return s->rpc().echo(b);
}
void WispDevice::identify(uint16_t ms) {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  device_control_request_t r{};
  r.has_identify_ms = true;
  r.identify_ms = ms;
  s->rpc().device_control(r);
}
void WispDevice::set_alias(const std::string &a) {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  device_control_request_t r{};
  if (a.find('\0') != a.npos ||
      !device_control_request_set_set_alias(&r, a.c_str()))
    throw WispError("Invalid alias");
  s->rpc().device_control(r);
}
void WispDevice::set_stream_config(const StreamConfig &c) {
  auto lock = s->lock_lifecycle<State::Exclusive>();
  std::lock_guard g(s->io);
  s->rpc().stream_set_config({c.flush_us, c.max_batch_bytes, c.default_tx_echo,
                              c.watchdog_ms, c.fifo1_flush_us});
  s->stream = c;
}
namespace {
struct TimedClockSync {
  ClockSyncSample sample;
  int64_t rtt_us;
};
TimedClockSync read_clock(WispExtClient &rpc) {
  auto before = now_us();
  auto r = rpc.get_clock_sync({});
  auto rtt_us = now_us() - before;
  return {{r.now_tim9_us, r.sof_fnr, r.sof_tim9_us, r.sof_count,
           before + rtt_us / 2}, rtt_us};
}
} // namespace
ClockSyncSample WispDevice::get_clock_sync() {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  return read_clock(s->rpc()).sample;
}
ClockEstimator WispDevice::sync_clock(unsigned n) {
  auto lock = s->lock_lifecycle<State::Shared>();
  struct Sample {
    uint64_t device_us;
    int64_t host_us, rtt_us;
  };
  std::vector<Sample> samples;
  samples.reserve(n);
  for (unsigned i = 0; i < n; ++i) {
    {
      std::lock_guard io(s->io);
      auto [p, rtt_us] = read_clock(s->rpc());
      std::lock_guard g(s->mu);
      samples.push_back({s->timeline.timestamp(p.now_tim9_us), p.host_us, rtt_us});
    }
    if (i + 1 < n)
      std::this_thread::sleep_for(milliseconds(2));
  }
  if (n >= 4) {
    std::stable_sort(samples.begin(), samples.end(),
                     [](auto &a, auto &b) { return a.rtt_us < b.rtt_us; });
    samples.resize(n / 2);
    // Feed the rolling estimator in acquisition order, not latency order.
    std::ranges::sort(samples, {}, &Sample::device_us);
  }
  std::lock_guard g(s->mu);
  for (auto &p : samples)
    s->clock.add_sample(p.device_us, p.host_us);
  return s->clock;
}
ClockEstimator WispDevice::clock_estimator() const {
  std::lock_guard g(s->mu);
  return s->clock;
}
namespace {
void validate_rules(bool ext, uint8_t off, std::span<const FilterRule> rules) {
  unsigned capacity = ext ? 16 : 32;
  if (off > capacity || rules.size() > capacity - off)
    throw WispError("Filter range exceeds table");
  uint32_t max = ext ? 0x1fffffffu : 0x7ffu;
  for (const auto &r : rules)
    if (r.id1 > max || r.id2 > max || uint8_t(r.mode) > 3 ||
        uint8_t(r.action) > 2 || (r.mode == FilterMode::Range && r.id1 > r.id2))
      throw WispError("Invalid hardware filter");
}
void write_rules(WispExtClient &rpc, bool ext, uint8_t off,
                 std::span<const FilterRule> rules, uint8_t flags, bool clear) {
  do {
    filter_set_request_t r{};
    r.is_ext = ext;
    r.clear_all = clear;
    r.offset = off;
    r.gfc_flags = flags;
    auto n = std::min(size_t(16), rules.size());
    r.rules.length = n * 12;
    for (size_t i = 0; i < n; ++i) {
      auto p = r.rules.data + 12 * i;
      auto &v = rules[i];
      p[0] = uint8_t(v.mode) | (uint8_t(v.action) << 2);
      le::put32(p + 4, v.id1);
      le::put32(p + 8, v.id2);
    }
    rpc.filter_set(r);
    clear = false;
    off += n;
    rules = rules.subspan(n);
  } while (!rules.empty());
}
} // namespace
void WispDevice::set_filters(const FilterTable &t) {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  validate_rules(false, 0, t.standard);
  validate_rules(true, 0, t.extended);
  if (uint8_t(t.policy.standard) > 2 || uint8_t(t.policy.extended) > 2)
    throw WispError("Invalid global filter action");
  auto flags = t.policy.to_gfc_flags();
  write_rules(s->rpc(), false, 0, t.standard, flags, true);
  if (!t.extended.empty())
    write_rules(s->rpc(), true, 0, t.extended, flags, false);
}
void WispDevice::update_filter_range(bool ext, uint8_t off,
                                     std::span<const FilterRule> r) {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  validate_rules(ext, off, r);
  auto flags = s->rpc().filter_get({0, ext, 0, 0}).gfc_flags;
  write_rules(s->rpc(), ext, off, r, flags, false);
}
FilterTable WispDevice::get_filters() {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  FilterTable t;
  for (bool ext : {false, true}) {
    auto &table = ext ? t.extended : t.standard;
    for (;;) {
      auto r = s->rpc().filter_get({0, ext, uint8_t(table.size()), 16});
      auto max = ext ? r.max_ext : r.max_std;
      t.policy = GlobalFilterPolicy::from_gfc_flags(r.gfc_flags);
      if (r.rules.length % 12 || table.size() + r.rules.length / 12 > max ||
          (!r.rules.length && table.size() < max))
        throw WispError("Invalid filter response");
      for (size_t i = 0; i < r.rules.length; i += 12) {
        auto p = r.rules.data + i;
        table.push_back({FilterMode(p[0] & 3), FilterAction((p[0] >> 2) & 3),
                         le::u32(p + 4), le::u32(p + 8)});
      }
      if (table.size() == max)
        break;
    }
  }
  return t;
}
void WispDevice::configure_slot(const SlotConfig &c) {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  auto &f = c.frame;
  if (!valid_tx(f))
    throw WispError("Invalid slot frame");
  sched_set_request_t r{};
  r.slot = c.slot;
  r.can_id = f.id;
  r.period_us = c.period_us;
  r.has_phase_us = true;
  r.phase_us = c.phase_us;
  r.dlc = can_len_to_dlc(f.len);
  r.flags = c.enabled | (f.extended << 1) | (f.fd << 2) | (f.brs << 3) |
            (f.rtr << 4) | (c.failsafe << 5) | (c.oneshot << 6);
  if (!f.rtr) {
    r.data.length = can_dlc_to_len(r.dlc);
    std::copy_n(f.data.begin(), f.len, r.data.data);
  }
  s->rpc().sched_set(r);
}
SlotStatus WispDevice::get_slot(uint8_t slot) {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  auto v = s->rpc().sched_get(slot);
  auto &r = v.cfg;
  SlotConfig c;
  c.slot = r.slot;
  c.period_us = r.period_us;
  c.phase_us = r.phase_us;
  c.enabled = r.flags & 1;
  c.failsafe = r.flags & 32;
  c.oneshot = r.flags & 64;
  auto &f = c.frame;
  f.id = r.can_id;
  f.len = can_dlc_to_len(r.dlc);
  f.extended = r.flags & 2;
  f.fd = r.flags & 4;
  f.brs = r.flags & 8;
  f.rtr = r.flags & 16;
  std::copy_n(r.data.data, r.data.length, f.data.begin());
  return {c, v.tx_ok, v.tx_err};
}
void WispDevice::control_slots(SchedAction a, uint8_t mask) {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  s->rpc().sched_ctrl(sched_action_t(a), mask);
}
OtaInfo WispDevice::ota_info() {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  return std::bit_cast<OtaInfo>(s->rpc().ota_info());
}
void WispDevice::ota_flash(std::span<const uint8_t> image, bool permanent,
                           std::function<void(OtaProgress)> cb) {
  auto lock = s->lock_lifecycle<State::Exclusive>();
  if (s->running)
    throw WispError("Stop CAN before flashing");
  auto &rpc = s->rpc();
  auto info = rpc.ota_info();
  if (!parse_mcuboot_image(image) || image.size() > info.max_image_bytes ||
      !info.max_chunk_bytes)
    throw WispError("Invalid MCUboot image or slot size");
  rpc.ota_begin(uint32_t(image.size()), crc32_ieee(image));
  uint32_t seq = 0;
  try {
    for (size_t pos = 0; pos < image.size();) {
      auto n = std::min(
          {image.size() - pos, size_t(info.max_chunk_bytes), size_t(192)});
      rpc.ota_write(seq++, image.subspan(pos, n));
      pos += n;
      if (cb) {
        State::FlashCallback callback(s.get());
        cb({uint32_t(pos), uint32_t(image.size())});
      }
    }
    rpc.ota_finish(permanent);
  } catch (...) {
    try {
      rpc.ota_abort();
    } catch (...) {
    }
    throw;
  }
}
void WispDevice::ota_confirm() {
  auto lock = s->lock_lifecycle<State::Shared>();
  std::lock_guard g(s->io);
  s->rpc().ota_confirm();
}
void WispDevice::reboot() {
  auto lock = s->lock_lifecycle<State::Exclusive>();
  std::lock_guard g(s->io);
  s->rpc().reboot();
}
} // namespace wispcan
