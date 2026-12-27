
# Creates per-boundary include roots so each target can only reach the
# headers that belong to its allowed dependency direction. The roots live in
# the build tree and contain symlinks to the real headers in include/.

set(PLUG_BOUNDARY_INCLUDE_ROOT "${CMAKE_BINARY_DIR}/boundary-include")
file(REMOVE_RECURSE "${PLUG_BOUNDARY_INCLUDE_ROOT}")

function(plug_create_include_root root_name)
    set(root "${PLUG_BOUNDARY_INCLUDE_ROOT}/${root_name}")
    file(MAKE_DIRECTORY "${root}")

    set(entries ${ARGN})
    foreach(entry IN LISTS entries)
        get_filename_component(entry_dir "${entry}" DIRECTORY)
        if(NOT entry_dir STREQUAL "")
            file(MAKE_DIRECTORY "${root}/${entry_dir}")
        endif()

        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E create_symlink
                "${PROJECT_SOURCE_DIR}/include/${entry}"
                "${root}/${entry}"
            RESULT_VARIABLE link_result
            )
        if(NOT link_result EQUAL 0)
            message(FATAL_ERROR "Failed to create boundary include link for ${entry} in ${root_name}")
        endif()
    endforeach()
endfunction()

plug_create_include_root(core
    core
    )
set(PLUG_CORE_INCLUDE_DIR "${PLUG_BOUNDARY_INCLUDE_ROOT}/core")

plug_create_include_root(application
    app
    )
set(PLUG_APPLICATION_INCLUDE_DIR "${PLUG_BOUNDARY_INCLUDE_ROOT}/application")

plug_create_include_root(mustang
    mustang
    com/Packet.h
    com/PacketSerializer.h
    com/IdLookup.h
    com/Mustang.h
    com/Connection.h
    com/CommunicationException.h
    data_structs.h
    effects_enum.h
    FxSlot.h
    SignalChain.h
    DeviceModel.h
    )
set(PLUG_MUSTANG_INCLUDE_DIR "${PLUG_BOUNDARY_INCLUDE_ROOT}/mustang")

plug_create_include_root(communication
    com/ConnectionFactory.h
    com/CommunicationException.h
    com/Mustang.h
    com/Connection.h
    com/UsbComm.h
    com/UsbContext.h
    com/UsbDevice.h
    data_structs.h
    effects_enum.h
    FxSlot.h
    SignalChain.h
    DeviceModel.h
    )
set(PLUG_COMMUNICATION_INCLUDE_DIR "${PLUG_BOUNDARY_INCLUDE_ROOT}/communication")

plug_create_include_root(usb
    com/UsbTransport.h
    com/UsbContext.h
    com/UsbDevice.h
    com/UsbException.h
    )
set(PLUG_USB_INCLUDE_DIR "${PLUG_BOUNDARY_INCLUDE_ROOT}/usb")

plug_create_include_root(usb_private
    com/LibUsbCompat.h
    )
set(PLUG_USB_PRIVATE_INCLUDE_DIR "${PLUG_BOUNDARY_INCLUDE_ROOT}/usb_private")

plug_create_include_root(libusb
    com/LibUsbCompat.h
    )
set(PLUG_LIBUSB_INCLUDE_DIR "${PLUG_BOUNDARY_INCLUDE_ROOT}/libusb")

plug_create_include_root(updater
    com/MustangUpdater.h
    com/Mustang.h
    com/Packet.h
    com/Connection.h
    data_structs.h
    effects_enum.h
    FxSlot.h
    SignalChain.h
    DeviceModel.h
    )
set(PLUG_UPDATER_INCLUDE_DIR "${PLUG_BOUNDARY_INCLUDE_ROOT}/updater")

plug_create_include_root(ui
    ui
    data_structs.h
    effects_enum.h
    FxSlot.h
    )
set(PLUG_UI_INCLUDE_DIR "${PLUG_BOUNDARY_INCLUDE_ROOT}/ui")

plug_create_include_root(composition
    composition
    )
set(PLUG_COMPOSITION_INCLUDE_DIR "${PLUG_BOUNDARY_INCLUDE_ROOT}/composition")

plug_create_include_root(version
    Version.h
    )
set(PLUG_VERSION_INCLUDE_DIR "${PLUG_BOUNDARY_INCLUDE_ROOT}/version")
