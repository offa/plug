find_package(GTest REQUIRED)


add_library(TestLibs INTERFACE)
target_link_libraries(TestLibs INTERFACE
    GTest::gmock_main
    )

add_subdirectory(mocks)
add_subdirectory(harness)



add_executable(MustangTest
                MustangTest.cpp
                PacketSerializerTest.cpp
                PacketTest.cpp
                FxSlotTest.cpp
                DeviceModelTest.cpp
                )
add_test(MustangTest MustangTest)
target_link_libraries(MustangTest PRIVATE
                        plug-mustang
                        plug-communication
                        TestLibs
                        LibUsbMocks
                        )



add_executable(CommunicationTest
                ConnectionFactoryTest.cpp
                UsbCommTest.cpp
                )
add_test(CommunicationTest CommunicationTest)
target_link_libraries(CommunicationTest PRIVATE
                        plug-communication
                        plug-mustang
                        TestLibs
                        UsbDeviceMock
                        )

add_executable(UsbTest
    UsbTest.cpp
    )
add_test(UsbTest UsbTest)
target_link_libraries(UsbTest PRIVATE
                        plug-communication-usb
                        TestLibs
                        LibUsbMocks
                        )


add_executable(UsbTransportTest UsbTransportTest.cpp)
add_test(UsbTransportTest UsbTransportTest)
target_link_libraries(UsbTransportTest PRIVATE
                        plug-communication-usb
                        plug-core
                        TestLibs
                        LibUsbMocks
                        )


add_executable(IdLookupTest IdLookupTest.cpp)
add_test(IdLookupTest IdLookupTest)
target_link_libraries(IdLookupTest PRIVATE
                        plug-mustang
                        TestLibs
                        )


add_executable(CoreTest CoreTest.cpp)
add_test(CoreTest CoreTest)
target_link_libraries(CoreTest PRIVATE
                        plug-core
                        TestLibs
                        )


add_executable(ApplicationSessionTest ApplicationSessionTest.cpp)
add_test(ApplicationSessionTest ApplicationSessionTest)
target_link_libraries(ApplicationSessionTest PRIVATE
                        plug-application
                        plug-core
                        TestFakes
                        TestLibs
                        )


add_executable(SimulatedMustangTest SimulatedMustangTest.cpp)
add_test(SimulatedMustangTest SimulatedMustangTest)
target_link_libraries(SimulatedMustangTest PRIVATE
                        plug-application
                        plug-mustang
                        plug-core
                        SimulatedMustang
                        TestLibs
                        )


add_executable(CompositionRootTest CompositionRootTest.cpp)
add_test(CompositionRootTest CompositionRootTest)
target_link_libraries(CompositionRootTest PRIVATE
                        plug-composition
                        plug-core
                        TestLibs
                        )


add_executable(MustangProfileTest MustangProfileTest.cpp)
add_test(MustangProfileTest MustangProfileTest)
target_link_libraries(MustangProfileTest PRIVATE
                        plug-mustang
                        plug-core
                        TestLibs
                        )


add_executable(MustangProtocolAdapterTest MustangProtocolAdapterTest.cpp)
add_test(MustangProtocolAdapterTest MustangProtocolAdapterTest)
target_link_libraries(MustangProtocolAdapterTest PRIVATE
                        plug-mustang
                        plug-core
                        TestLibs
                        )


add_executable(UiLifecycleTest UiLifecycleTest.cpp)
add_test(UiLifecycleTest UiLifecycleTest)
set_tests_properties(UiLifecycleTest PROPERTIES
                        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
                        )
target_link_libraries(UiLifecycleTest PRIVATE
                        plug-ui
                        TestFakes
                        Qt6::Widgets
                        GTest::gmock
                        )

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(${CMAKE_SOURCE_DIR}/cmake/template/SourceDir.h.in
               ${CMAKE_CURRENT_BINARY_DIR}/generated/SourceDir.h
               @ONLY
               )

add_executable(ExtensibilityTest ExtensibilityTest.cpp)
add_test(ExtensibilityTest ExtensibilityTest)
set_tests_properties(ExtensibilityTest PROPERTIES
                        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
                        )
target_include_directories(ExtensibilityTest PRIVATE
                        "${CMAKE_CURRENT_BINARY_DIR}/generated"
                        )
target_link_libraries(ExtensibilityTest PRIVATE
                        plug-ui
                        plug-application
                        plug-core
                        TestFakes
                        Qt6::Widgets
                        GTest::gmock
                        )

add_test(NAME DependencyBoundaryTest
         COMMAND ${CMAKE_COMMAND}
                 -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/DependencyBoundaryTest.cmake
         )


add_custom_target(unittest MustangTest
                        COMMAND CommunicationTest
                        COMMAND UsbTest
                        COMMAND UsbTransportTest
                        COMMAND IdLookupTest
                        COMMAND CoreTest
                        COMMAND ApplicationSessionTest
                        COMMAND SimulatedMustangTest
                        COMMAND CompositionRootTest
                        COMMAND MustangProfileTest
                        COMMAND MustangProtocolAdapterTest
                        COMMAND ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=offscreen $<TARGET_FILE:UiLifecycleTest>
                        COMMAND ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=offscreen $<TARGET_FILE:ExtensibilityTest>
                        COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/DependencyBoundaryTest.cmake

                        COMMENT "Running unittests\n\n"
                        VERBATIM
                        )
