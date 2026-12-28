add_subdirectory(com)
add_subdirectory(ui)

add_executable(plug Main.cpp)
set_target_properties(plug PROPERTIES WIN32_EXECUTABLE ON)
target_link_libraries(plug
                        PRIVATE
                            plug-version
                            plug-ui
                            plug-mustang
                            plug-communication
                            plug-communication-usb
                            plug-libusb
                            plug-updater
                            build-libs
                        )

install(TARGETS plug EXPORT plug-config DESTINATION ${CMAKE_INSTALL_BINDIR})

if( WIN32 )
    # Application icon and version information
    configure_file(${TEMPLATE_DIR}/plug.rc.in ${GENERATED_DIR}/plug.rc @ONLY)
    target_sources(plug PRIVATE ${GENERATED_DIR}/plug.rc)

    # Deploy the libraries next to the application. Qt loads its plugins at runtime, windeployqt takes care of those
    find_program(WINDEPLOYQT windeployqt)
    get_filename_component(LIBUSB_LIBRARY_DIR "${libusb-1.0_LIBRARY}" DIRECTORY)
    find_file(LIBUSB_DLL libusb-1.0.dll HINTS "${LIBUSB_LIBRARY_DIR}/../bin" NO_DEFAULT_PATH)

    if( NOT WINDEPLOYQT OR NOT LIBUSB_DLL )
        message(FATAL_ERROR "windeployqt or libusb-1.0.dll not found, see doc/Setup.md")
    endif()

    add_custom_command(TARGET plug POST_BUILD
                        COMMAND ${WINDEPLOYQT} --no-translations --no-compiler-runtime
                            --no-system-d3d-compiler --no-system-dxc-compiler
                            --skip-plugin-types generic,imageformats,networkinformation,tls
                            "$<TARGET_FILE:plug>"
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${LIBUSB_DLL}" "$<TARGET_FILE_DIR:plug>"
                        VERBATIM
                        )

    # Install the libraries and plugins deployed to the build directory
    install(DIRECTORY "$<TARGET_FILE_DIR:plug>/"
            DESTINATION ${CMAKE_INSTALL_BINDIR}
            FILES_MATCHING PATTERN "*.dll"
            PATTERN "CMakeFiles" EXCLUDE
            PATTERN "*_autogen" EXCLUDE
            PATTERN "com" EXCLUDE
            PATTERN "ui" EXCLUDE
            )
endif()
