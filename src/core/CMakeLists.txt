add_library(plug-core
    Control.cpp
    DeviceState.cpp
    Profile.cpp
    Progress.cpp
    )

target_include_directories(plug-core PUBLIC "${PLUG_CORE_INCLUDE_DIR}")
