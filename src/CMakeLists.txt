add_subdirectory(core)
add_subdirectory(app)
add_subdirectory(com)
add_subdirectory(composition)
add_subdirectory(ui)

add_executable(plug Main.cpp)
target_link_libraries(plug
                        PRIVATE
                            plug-version
                            plug-ui
                            plug-composition
                            plug-mustang
                            plug-communication
                            plug-communication-usb
                            plug-libusb
                            plug-updater
                            build-libs
                        )

install(TARGETS plug EXPORT plug-config DESTINATION ${CMAKE_INSTALL_BINDIR})
