add_library(plug-application
    Executor.cpp
    ApplicationSession.cpp
    )

target_include_directories(plug-application PUBLIC "${PLUG_APPLICATION_INCLUDE_DIR}")
target_link_libraries(plug-application PUBLIC plug-core)
