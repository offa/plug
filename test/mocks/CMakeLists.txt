add_library(LibUsbMocks LibUsbMocks.cpp)
target_link_libraries(LibUsbMocks PRIVATE TestLibs)
target_include_directories(LibUsbMocks
    PUBLIC "${libusb-1.0_INCLUDE_DIR}"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PLUG_USB_PRIVATE_INCLUDE_DIR}"
    )

add_library(UsbDeviceMock UsbDeviceMock.cpp)
target_link_libraries(UsbDeviceMock PRIVATE TestLibs)
target_include_directories(UsbDeviceMock PUBLIC "${PLUG_USB_INCLUDE_DIR}")

if ("${CMAKE_CXX_COMPILER_ID}" STREQUAL "Clang")
    target_compile_options(LibUsbMocks PUBLIC -Wno-gnu-zero-variadic-macro-arguments)
    target_compile_options(UsbDeviceMock PUBLIC -Wno-gnu-zero-variadic-macro-arguments)
endif()
