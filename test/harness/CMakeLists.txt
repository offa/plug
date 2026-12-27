add_library(SimulatedMustang SimulatedMustang.cpp)
target_link_libraries(SimulatedMustang PUBLIC plug-mustang plug-core)
target_include_directories(SimulatedMustang PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")

add_library(TestFakes FakeApplication.cpp)
target_link_libraries(TestFakes PUBLIC plug-core)
target_include_directories(TestFakes PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
