add_library(SimulatedMustang SimulatedMustang.cpp)
target_link_libraries(SimulatedMustang PUBLIC plug-mustang plug-core)
target_include_directories(SimulatedMustang PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
