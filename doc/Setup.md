# Setup

Packages required to build the software, on top of CMake (≥ 3.12) and a C++20-capable compiler (e.g. GCC or Clang).

Unit tests are built by default. End users can disable them with the CMake option `PLUG_UNITTEST` (e.g. `cmake -DPLUG_UNITTEST=OFF ..`), which also avoids the development dependencies below.

## Arch Linux

```sh
sudo pacman -S \
    base-devel \
    cmake \
    libusb \
    qt6-base
```

## Debian / Ubuntu

```sh
sudo apt-get install \
    build-essential \
    cmake \
    pkg-config \
    qt6-base-dev \
    libglx-dev \
    libgl1-mesa-dev \
    libusb-1.0-0-dev
```

## Windows

Requires Visual Studio 2022 or later with the *Desktop development with C++* workload, and [Conan 2](https://conan.io/downloads). Conan provides Qt, libusb and Google Test; Qt is built from source on the first install, which can take a while.

In a *x64 Native Tools Command Prompt*:

```bat
conan profile detect
conan install . --output-folder=build --build=missing -s build_type=Release -s compiler.cppstd=20 -c tools.cmake.cmaketoolchain:generator=Ninja -c tools.graph:skip_binaries=False
cmake --preset conan-release
cmake --build build
cmake --build build --target unittest
```

`conan profile detect` is only needed once. `tools.graph:skip_binaries=False` is required to collect the licenses of the libraries linked into Qt. The `cmake --preset` command requires CMake 3.23 or later.

The application is `build\src\plug.exe`.

To create a portable ZIP package (`plug-<version>-win64.zip`) including all required libraries:

```bat
cd build
cpack
```

### USB driver

No additional driver is required, the amplifier works with the default Windows driver (tested with a Mustang I/II v2).

Updating the amplifier firmware is disabled on Windows, as it is untested.

## Development dependencies

For development [*Google Test*](https://github.com/google/googletest) (`gtest`) is needed for testing.

It can be installed via the system package manager (Arch: `gtest`, Debian/Ubuntu: `libgtest-dev libgmock-dev`), [Conan](https://conan.io/center/recipes/gtest) or built from source.
