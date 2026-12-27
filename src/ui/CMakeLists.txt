set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

add_library(plug-ui amp_advanced.cpp
                    amplifier.cpp
                    defaulteffects.cpp
                    effect.cpp
                    library.cpp
                    loadfromamp.cpp
                    loadfromfile.cpp
                    mainwindow.cpp
                    ProfileView.cpp
                    quickpresets.cpp
                    save_effects.cpp
                    saveonamp.cpp
                    savetofile.cpp
                    settings.cpp
                    SessionStateAdapter.cpp
                    )

target_include_directories(plug-ui PUBLIC "${PLUG_UI_INCLUDE_DIR}")
target_link_libraries(plug-ui
                        PUBLIC
                            Qt6::Widgets
                            Qt6::Gui
                            Qt6::Core
                            plug-application
                            plug-core
                        )
