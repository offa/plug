
if( WIN32 )
    # Include the Visual C++ runtime, so it doesn't have to be installed by the user
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
    include(InstallRequiredSystemLibraries)

    install(FILES ${CMAKE_SOURCE_DIR}/LICENSE DESTINATION . RENAME LICENSE.txt)

    # Third party licenses, collected by Conan (see conanfile.py)
    if( PLUG_LICENSES_DIR )
        install(DIRECTORY ${PLUG_LICENSES_DIR}/ DESTINATION licenses)
    else()
        message(WARNING "PLUG_LICENSES_DIR not set, the package will not include third party licenses")
    endif()

    set(CPACK_GENERATOR ZIP)
    set(CPACK_PACKAGE_VENDOR "offa")
    include(CPack)
endif()
