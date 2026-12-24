#include "wispcan/device.hpp"
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
namespace py = pybind11;
using namespace wispcan;
using namespace pybind11::literals;
using Unlocked = py::call_guard<py::gil_scoped_release>;
void bind_management(py::module_ &);
void bind_device(py::module_ &);
namespace {
void set_data(CanFrame &f, py::buffer buf) {
  auto info = buf.request();
  if (info.itemsize != 1 || info.size > 64)
    throw py::value_error("CAN payload must contain at most 64 bytes");
  std::array<uint8_t, 64> data{};
  if (PyBuffer_ToContiguous(data.data(), info.view(), info.size, 'C') < 0)
    throw py::error_already_set();
  f.data = data;
  f.len = static_cast<uint8_t>(info.size);
}
} // namespace
PYBIND11_MODULE(_wispcan, m) {
  py::register_exception<WispError>(m, "WispError");
  py::class_<CanFrame>(m, "CanFrame")
      .def(py::init([](uint32_t id, py::buffer data, bool fd, bool brs,
                       bool extended, bool rtr, bool esi, bool tx_echo,
                       uint16_t tag) {
             CanFrame f;
             f.id = id;
             f.fd = fd;
             f.brs = brs;
             f.extended = extended;
             f.rtr = rtr;
             f.esi = esi;
             f.tx_echo = tx_echo;
             f.tx_tag = tag;
             set_data(f, data);
             if (!valid_tx(f))
               throw py::value_error("Invalid CAN ID, flags or length");
             return f;
           }),
           "id"_a = 0, "data"_a = py::bytes(""), py::kw_only(), "fd"_a = true,
           "brs"_a = true, "extended"_a = false, "rtr"_a = false,
           "esi"_a = false, "tx_echo"_a = false, "tx_tag"_a = 0)
      .def_property(
          "data",
          [](const CanFrame &f) {
            return py::bytes(reinterpret_cast<const char *>(f.data.data()),
                             f.len);
          },
          set_data)
      .def_property(
          "len", [](const CanFrame &f) { return f.len; },
          [](CanFrame &f, unsigned n) {
            if (n > 64)
              throw py::value_error("len exceeds 64");
            f.len = n;
          })

      .def_readwrite("id", &CanFrame::id)
      .def_readwrite("extended", &CanFrame::extended)
      .def_readwrite("rtr", &CanFrame::rtr)
      .def_readwrite("fd", &CanFrame::fd)
      .def_readwrite("brs", &CanFrame::brs)
      .def_readwrite("esi", &CanFrame::esi)
      .def_readwrite("tx_echo", &CanFrame::tx_echo)
      .def_readwrite("fifo1", &CanFrame::fifo1)
      .def_readwrite("tx_tag", &CanFrame::tx_tag)
      .def_readwrite("timestamp_us", &CanFrame::timestamp_us)
      .def_readwrite("host_timestamp_us", &CanFrame::host_timestamp_us);
  py::enum_<TxStatus>(m, "TxStatus")
      .value("Ok", TxStatus::Ok)
      .value("QueueFull", TxStatus::QueueFull)
      .value("Aborted", TxStatus::Aborted)
      .value("BusOff", TxStatus::BusOff)
      .value("OneShotLost", TxStatus::OneShotLost)
      .value("Stopped", TxStatus::Stopped);
  py::enum_<TdcMode>(m, "TdcMode")
      .value("Auto", TdcMode::Auto)
      .value("Manual", TdcMode::Manual)
      .value("Off", TdcMode::Off);
  py::enum_<FilterMode>(m, "FilterMode")
      .value("Range", FilterMode::Range)
      .value("Dual", FilterMode::Dual)
      .value("Mask", FilterMode::Mask)
      .value("Disabled", FilterMode::Disabled);
  py::enum_<FilterAction>(m, "FilterAction")
      .value("Fifo0", FilterAction::Fifo0)
      .value("Fifo1", FilterAction::Fifo1)
      .value("Reject", FilterAction::Reject);
  py::enum_<CanMode>(m, "CanMode")
      .value("Fd", CanMode::Fd)
      .value("Loopback", CanMode::Loopback)
      .value("ListenOnly", CanMode::ListenOnly)
      .value("OneShot", CanMode::OneShot)
      .value("TxFifoOrder", CanMode::TxFifoOrder)
      .value("AutoRecover", CanMode::AutoRecover)
      .value("ErrEvents", CanMode::ErrEvents)
      .def(
          "__or__", [](CanMode a, CanMode b) { return a | b; },
          py::is_operator());
  py::enum_<SchedAction>(m, "SchedAction")
      .value("Stop", SchedAction::Stop)
      .value("Start", SchedAction::Start)
      .value("Clear", SchedAction::Clear);
  py::enum_<BackendKind>(m, "BackendKind")
      .value("WispNative", BackendKind::WispNative)
      .value("GsUsb", BackendKind::GsUsb)
      .value("SocketCan", BackendKind::SocketCan);
  py::class_<BitrateConfig>(m, "BitrateConfig")
      .def(py::init<>())
      .def_readwrite("nominal_bitrate", &BitrateConfig::nominal_bitrate)
      .def_readwrite("data_bitrate", &BitrateConfig::data_bitrate)
      .def_readwrite("fd", &BitrateConfig::fd)
      .def_readwrite("nominal_sample_point",
                     &BitrateConfig::nominal_sample_point)
      .def_readwrite("data_sample_point", &BitrateConfig::data_sample_point)
      .def_readwrite("tdc_mode", &BitrateConfig::tdc_mode)
      .def_readwrite("tdco", &BitrateConfig::tdco)
      .def_readwrite("tdcf", &BitrateConfig::tdcf)
      .def_readwrite("loopback", &BitrateConfig::loopback)
      .def_readwrite("listen_only", &BitrateConfig::listen_only);
  py::class_<StreamConfig>(m, "StreamConfig")
      .def(py::init<>())
      .def_readwrite("flush_us", &StreamConfig::flush_us)
      .def_readwrite("max_batch_bytes", &StreamConfig::max_batch_bytes)
      .def_readwrite("default_tx_echo", &StreamConfig::default_tx_echo)
      .def_readwrite("watchdog_ms", &StreamConfig::watchdog_ms)
      .def_readwrite("fifo1_flush_us", &StreamConfig::fifo1_flush_us);
  py::class_<FilterRule>(m, "FilterRule")
      .def(py::init<>())
      .def_readwrite("mode", &FilterRule::mode)
      .def_readwrite("action", &FilterRule::action)
      .def_readwrite("id1", &FilterRule::id1)
      .def_readwrite("id2", &FilterRule::id2);
  py::class_<FilterTable>(m, "FilterTable")
      .def(py::init<>())
      .def_readwrite("policy", &FilterTable::policy)
      .def_readwrite("standard", &FilterTable::standard)
      .def_readwrite("extended", &FilterTable::extended);
  py::class_<SendBatchOptions>(m, "SendBatchOptions")
      .def(py::init<>())
      .def_readwrite("expect_rx", &SendBatchOptions::expect_rx)
      .def_readwrite("expect_timeout_us", &SendBatchOptions::expect_timeout_us)
      .def_readwrite("flush_hint", &SendBatchOptions::flush_hint);
  py::class_<BatchMeta>(m, "BatchMeta")
      .def(py::init<>())
      .def_readwrite("frame_count", &BatchMeta::frame_count)
      .def_readwrite("flags", &BatchMeta::flags)
      .def_readwrite("batch_seq", &BatchMeta::batch_seq)
      .def_readwrite("base_ts_us", &BatchMeta::base_ts_us);
  py::class_<TxAck>(m, "TxAck")
      .def(py::init<>())
      .def_readwrite("tx_tag", &TxAck::tx_tag)
      .def_readwrite("status", &TxAck::status)
      .def_readwrite("orig_len", &TxAck::orig_len)
      .def_readwrite("timestamp_us", &TxAck::timestamp_us);
  py::class_<BusEvent>(m, "BusEvent")
      .def(py::init<>())
      .def_readwrite("can_state", &BusEvent::can_state)
      .def_readwrite("tec", &BusEvent::tec)
      .def_readwrite("rec", &BusEvent::rec)
      .def_readwrite("lec", &BusEvent::lec)
      .def_readwrite("dlec", &BusEvent::dlec)
      .def_readwrite("event_flags", &BusEvent::event_flags)
      .def_readwrite("rx_overrun_delta", &BusEvent::rx_overrun_delta)
      .def_readwrite("tx_drop_delta", &BusEvent::tx_drop_delta)
      .def_readwrite("timestamp_us", &BusEvent::timestamp_us);
  py::class_<DecodedBatch>(m, "DecodedBatch")
      .def(py::init<>())
      .def_readwrite("meta", &DecodedBatch::meta)
      .def_readwrite("frames", &DecodedBatch::frames)
      .def_readwrite("acks", &DecodedBatch::acks)
      .def_readwrite("events", &DecodedBatch::events);
  py::class_<GlobalFilterPolicy>(m, "GlobalFilterPolicy")
      .def(py::init<>())
      .def("to_gfc_flags", &GlobalFilterPolicy::to_gfc_flags)
      .def_static("from_gfc_flags", &GlobalFilterPolicy::from_gfc_flags)
      .def_readwrite("standard", &GlobalFilterPolicy::standard)
      .def_readwrite("extended", &GlobalFilterPolicy::extended)
      .def_readwrite("reject_standard_rtr",
                     &GlobalFilterPolicy::reject_standard_rtr)
      .def_readwrite("reject_extended_rtr",
                     &GlobalFilterPolicy::reject_extended_rtr);
  py::class_<TimestampUnwrapper>(m, "TimestampUnwrapper")
      .def(py::init<>())
      .def("unwrap", &TimestampUnwrapper::unwrap);
  py::class_<ClockEstimator>(m, "ClockEstimator")
      .def(py::init<>())
      .def("add_sample", &ClockEstimator::add_sample)
      .def("has_lock", &ClockEstimator::has_lock)
      .def("sample_count", &ClockEstimator::sample_count)
      .def("slope_ppm", &ClockEstimator::slope_ppm)
      .def("rms_error_us", &ClockEstimator::rms_error_us)
      .def("host_to_device_us", &ClockEstimator::host_to_device_us)
      .def("device_to_host_us", &ClockEstimator::device_to_host_us);
  m.def("needs_zlp", &needs_zlp);
  m.def(
      "encode_tx_batches",
      [](const std::vector<CanFrame> &f, const SendBatchOptions &o,
         size_t limit) {
        py::list l;
        for (auto &b : encode_tx_batches(f, o, limit))
          l.append(py::bytes(reinterpret_cast<const char *>(b.bytes.data()),
                             b.bytes.size()));
        return l;
      },
      "frames"_a, "options"_a = SendBatchOptions{}, "max_batch_bytes"_a = 512);
  m.def(
      "decode_rx_batch",
      [](py::bytes bytes, TimestampUnwrapper &u, const ClockEstimator *c) {
        std::string b = bytes;
        DecodedBatch d;
        if (!decode_rx_batch(
                {reinterpret_cast<const uint8_t *>(b.data()), b.size()}, u, c,
                d))
          throw py::value_error("Invalid native batch");
        return d;
      },
      "data"_a, "unwrapper"_a, "clock"_a = nullptr);
  bind_management(m);
  bind_device(m);
}
