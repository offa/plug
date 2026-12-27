add_library(plug-composition ApplicationRuntime.cpp)

target_include_directories(plug-composition PUBLIC "${PLUG_COMPOSITION_INCLUDE_DIR}")
target_link_libraries(plug-composition
    PUBLIC plug-application
    PRIVATE plug-mustang plug-communication-usb plug-libusb
    )
