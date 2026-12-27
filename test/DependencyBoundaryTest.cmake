if(NOT DEFINED SOURCE_DIR)
    message(FATAL_ERROR "SOURCE_DIR is required")
endif()

function(assert_includes_do_not_match label pattern)
    set(files ${ARGN})
    foreach(file IN LISTS files)
        file(STRINGS "${file}" include_lines REGEX "^[ \t]*#include")
        foreach(line IN LISTS include_lines)
            if(line MATCHES "${pattern}")
                message(FATAL_ERROR "${label}: forbidden include '${line}' in ${file}")
            endif()
        endforeach()
    endforeach()
endfunction()

file(GLOB_RECURSE ui_files
    "${SOURCE_DIR}/src/ui/*.cpp"
    "${SOURCE_DIR}/src/ui/*.h"
    "${SOURCE_DIR}/include/ui/*.h"
    )
assert_includes_do_not_match("UI boundary"
    "(com/|mustang/|libusb|Packet|SignalChain|DeviceModel)"
    ${ui_files}
    )

file(GLOB_RECURSE core_files
    "${SOURCE_DIR}/src/core/*.cpp"
    "${SOURCE_DIR}/include/core/*.h"
    )
assert_includes_do_not_match("Core boundary"
    "(app/|com/|mustang/|ui/|libusb|<Q[A-Z]|Qt)"
    ${core_files}
    )

file(GLOB_RECURSE app_files
    "${SOURCE_DIR}/src/app/*.cpp"
    "${SOURCE_DIR}/include/app/*.h"
    )
assert_includes_do_not_match("Application boundary"
    "(com/|mustang/|ui/|libusb|<Q[A-Z]|Qt)"
    ${app_files}
    )

set(mustang_files
    "${SOURCE_DIR}/include/mustang/Profiles.h"
    "${SOURCE_DIR}/include/mustang/ProtocolAdapter.h"
    "${SOURCE_DIR}/src/com/Mustang.cpp"
    "${SOURCE_DIR}/src/com/MustangProfiles.cpp"
    "${SOURCE_DIR}/src/com/MustangProtocolAdapter.cpp"
    "${SOURCE_DIR}/src/com/Packet.cpp"
    "${SOURCE_DIR}/src/com/PacketSerializer.cpp"
    )
assert_includes_do_not_match("Mustang protocol boundary"
    "(ui/|libusb|com/Usb|<Q[A-Z]|Qt)"
    ${mustang_files}
    )

set(usb_files
    "${SOURCE_DIR}/include/com/UsbTransport.h"
    "${SOURCE_DIR}/include/com/UsbContext.h"
    "${SOURCE_DIR}/include/com/UsbDevice.h"
    "${SOURCE_DIR}/include/com/UsbException.h"
    "${SOURCE_DIR}/src/com/UsbTransport.cpp"
    "${SOURCE_DIR}/src/com/UsbDevice.cpp"
    "${SOURCE_DIR}/src/com/UsbContext.cpp"
    "${SOURCE_DIR}/src/com/UsbException.cpp"
    )
assert_includes_do_not_match("USB adapter boundary"
    "(mustang/|ui/|com/Mustang|com/Packet|com/IdLookup|SignalChain|data_structs|DeviceModel|effects_enum|FxSlot|<Q[A-Z]|Qt)"
    ${usb_files}
    )
