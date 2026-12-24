#include "wispcan/device.hpp"
#include <pybind11/functional.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
namespace py = pybind11;
using namespace wispcan;
using namespace pybind11::literals;
using Unlocked = py::call_guard<py::gil_scoped_release>;
void bind_device(py::module_ &m) {
  using D = WispDevice;
  py::class_<D>(m, "WispDevice", py::release_gil_before_calling_cpp_dtor())
      .def_static("enumerate", &D::enumerate, "probe_aliases"_a = false,
                  Unlocked{})
      .def_static("open_first", &D::open_first, "prefer_native"_a = true,
                  Unlocked{})
      .def_static("open", &D::open, Unlocked{})
      .def_static("open_by_alias", &D::open_by_alias, Unlocked{})
      .def(
          "configure",
          [](D &d, BitrateConfig value) {
            py::gil_scoped_release unlock;
            d.configure(value);
          },
          "config"_a = BitrateConfig{})
      .def("send",
           [](D &d, CanFrame value) {
             py::gil_scoped_release unlock;
             d.send(value);
           })
      .def("receive", &D::receive, "timeout_us"_a = 2000, Unlocked{})
      .def("receive_batch", &D::receive_batch, "max_frames"_a = 63,
           "timeout_us"_a = 2000, Unlocked{})
      .def("get_slot", &D::get_slot, Unlocked{})
      .def("sync_clock", &D::sync_clock, "samples"_a = 8, Unlocked{})
      .def("close", &D::close, Unlocked{})
      .def("stop", &D::stop, Unlocked{})
      .def("recover", &D::recover, Unlocked{})
      .def("abort_tx", &D::abort_tx, Unlocked{})
      .def("reset_stats", &D::reset_stats, Unlocked{})
      .def("identify", &D::identify, Unlocked{})
      .def("set_alias", &D::set_alias, Unlocked{})
      .def("capabilities", &D::capabilities, Unlocked{})
      .def("device_info", &D::device_info, Unlocked{})
      .def("link_diag", &D::link_diag, Unlocked{})
      .def("stats", &D::stats, Unlocked{})
      .def("set_stream_config",
           [](D &d, StreamConfig value) {
             py::gil_scoped_release unlock;
             d.set_stream_config(value);
           })
      .def("set_filters",
           [](D &d, FilterTable value) {
             py::gil_scoped_release unlock;
             d.set_filters(value);
           })
      .def("get_filters", &D::get_filters, Unlocked{})
      .def("get_clock_sync", &D::get_clock_sync, Unlocked{})
      .def("clock_estimator", &D::clock_estimator, Unlocked{})
      .def("configure_slot",
           [](D &d, SlotConfig value) {
             py::gil_scoped_release unlock;
             d.configure_slot(value);
           })
      .def("control_slots", &D::control_slots, Unlocked{})
      .def("ota_info", &D::ota_info, Unlocked{})
      .def("ota_confirm", &D::ota_confirm, Unlocked{})
      .def("reboot", &D::reboot, Unlocked{})
      .def("start", py::overload_cast<>(&D::start), Unlocked{})
      .def("start", py::overload_cast<CanMode>(&D::start), Unlocked{})
      .def(
          "send_batch",
          [](D &d, const std::vector<CanFrame> &fs, SendBatchOptions o) {
            d.send_batch(fs, o);
          },
          "frames"_a, "options"_a = SendBatchOptions{}, Unlocked{})
      .def(
          "exchange",
          [](D &d, const std::vector<CanFrame> &fs, uint8_t n, uint32_t us) {
            return d.exchange(fs, n, us);
          },
          "tx_frames"_a, "expect_rx"_a, "timeout_us"_a = 2000, Unlocked{})
      .def(
          "update_filter_range",
          [](D &d, bool ext, uint8_t off,
             const std::vector<FilterRule> &rules) {
            d.update_filter_range(ext, off, rules);
          },
          Unlocked{})
      .def("echo",
           [](D &d, std::string bytes) {
             std::vector<uint8_t> result;
             {
               py::gil_scoped_release unlock;
               result = d.echo({reinterpret_cast<const uint8_t *>(bytes.data()),
                                bytes.size()});
             }
             return py::bytes(reinterpret_cast<const char *>(result.data()),
                              result.size());
           })
      .def(
          "ota_flash",
          [](D &d, std::string bytes, bool permanent) {
            d.ota_flash(
                {reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()},
                permanent);
          },
          "image"_a, "permanent"_a = false, Unlocked{})
      .def("set_rx_callback", &D::set_rx_callback, Unlocked{})
      .def("set_tx_ack_callback", &D::set_tx_ack_callback, Unlocked{})
      .def("set_bus_event_callback", &D::set_bus_event_callback, Unlocked{})
      .def(
          "__enter__", [](D &d) -> D & { return d; },
          py::return_value_policy::reference_internal)
      .def("__exit__", [](D &d, py::object, py::object, py::object) {
        py::gil_scoped_release unlock;
        d.close();
      });
  m.def("enumerate", &D::enumerate, "probe_aliases"_a = false, Unlocked{});
}
