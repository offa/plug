
macro(enable_sanitizer san)
    set(SAN_FLAG "-fsanitize=${san}")
    add_compile_options(${SAN_FLAG})
    add_link_options(${SAN_FLAG})
endmacro()


if( PLUG_SANITIZER_ASAN )
    enable_sanitizer(address)
endif()

if( PLUG_SANITIZER_UBSAN )
    enable_sanitizer(undefined)
endif()

