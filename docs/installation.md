# Installation

Build `wispcan-sdk` from source for C++, C11, or Python, or install the CMake package for downstream projects.

## Prerequisites

- CMake 3.24 or newer
- A C++23 compiler and standard library (C11 compiler for C consumers)
- `libusb` development files
- Astrial (`usb` component), Wirelink (`cpp_usb_ctrl` component), and the host `wlc` schema compiler
- For Python bindings: Python 3.9 or newer with development headers and `pybind11` 3.0 or newer

Place source checkouts of Astrial, Wirelink, and `wlc` beside `wispcan-sdk`:

```text
parent/
  wispcan-sdk/
  astrial/
  wirelink/
  wlc/target/release/wlc
```

Alternatively, install Astrial and Wirelink and point `CMAKE_PREFIX_PATH` at their installation prefixes. Set `-DWIRELINK_WLC_EXECUTABLE=/path/to/wlc` if `wlc` is not on `PATH` or in the sibling directory. The `wlc` binary must match the Wirelink major version. Only the `wisp_host` node is generated from `protocols/wisp_ext.wl`.

## Build and Run Offline Tests

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

For multi-configuration generators such as Visual Studio or Ninja Multi-Config, pass `--config Release` to `cmake --build` and `-C Release` to `ctest`.

Verify the Python module from the build tree without touching USB hardware:

```sh
PYTHONPATH=build/python python3 -c "import wispcan; print(wispcan.CanFrame(1, b'hello').data)"
```

All tests use in-memory frames and backends. Importing `wispcan` does not scan USB.

## CMake Options

| Option | Default | Effect |
| --- | --- | --- |
| `WISPCAN_BUILD_PYTHON` | `ON` | Build the `_wispcan` pybind11 extension and `wispcan` Python package. |
| `WISPCAN_BUILD_TESTS` | `ON` | Build and register the offline CTest suite. |
| `WISPCAN_BUILD_EXAMPLES` | `ON` | Build the `motor_loop` C++ example executable. |
| `WISPCAN_ENABLE_SOCKETCAN` | `ON` on Linux, `OFF` elsewhere | Compile Linux SocketCAN backend support. |
| `WISPCAN_ASTRIAL_DIR` | `../astrial` | Path to a sibling Astrial source tree if not using an installed package. |
| `WISPCAN_WIRELINK_DIR` | `../wirelink` | Path to a sibling Wirelink source tree if not using an installed package. |
| `WIRELINK_WLC_EXECUTABLE` | Auto-detected | Path to the `wlc` compiler executable. |

## Install the Python Package

Build and install the Python package into your active environment with the same native build dependencies available:

```sh
python3 -m pip install .
```

The `pyproject.toml` build uses `scikit-build-core` and disables tests and examples automatically.

> [!NOTE]
> Prebuilt wheels on PyPI are planned. Until they are published, install from a source checkout.

## Install and Consume from CMake

Install the shared library, public headers, and CMake config package:

```sh
cmake --install build --prefix "$PWD/build/prefix"
```

Point your application's `CMAKE_PREFIX_PATH` at the install prefix, then link `wispcan::wispcan`:

```cmake
find_package(wispcan CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE wispcan::wispcan)
```

C++ consumers include `<wispcan/device.hpp>`. C consumers include `<wispcan/wispcan_c.h>`.
