
add_library(plug-mustang
    Mustang.cpp
    PacketSerializer.cpp
    Packet.cpp
    MustangProfiles.cpp
    MustangProtocolAdapter.cpp
    )
target_include_directories(plug-mustang PUBLIC "${PLUG_MUSTANG_INCLUDE_DIR}")
target_link_libraries(plug-mustang PUBLIC plug-core)
add_library(plug-communication
    UsbComm.cpp
    ConnectionFactory.cpp
    )
target_include_directories(plug-communication PUBLIC "${PLUG_COMMUNICATION_INCLUDE_DIR}")

add_library(plug-communication-usb
    UsbContext.cpp
    UsbException.cpp
    UsbDevice.cpp
    UsbTransport.cpp
    )
target_include_directories(plug-communication-usb
    PUBLIC "${PLUG_USB_INCLUDE_DIR}"
    PRIVATE "${PLUG_USB_PRIVATE_INCLUDE_DIR}"
    )
target_link_libraries(plug-communication-usb PRIVATE libusb-1.0::libusb-1.0)
target_link_libraries(plug-communication-usb PUBLIC plug-core)

add_library(plug-libusb LibUsbCompat.cpp)
target_include_directories(plug-libusb PUBLIC "${PLUG_LIBUSB_INCLUDE_DIR}")
target_link_libraries(plug-libusb PUBLIC libusb-1.0::libusb-1.0)

add_library(plug-updater MustangUpdater.cpp)
target_include_directories(plug-updater PRIVATE "${PLUG_UPDATER_INCLUDE_DIR}")
target_link_libraries(plug-updater PRIVATE libusb-1.0::libusb-1.0)
