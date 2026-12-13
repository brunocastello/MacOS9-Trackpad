cmake_minimum_required(VERSION 3.16)
project(TrackpadScroll C)

# A 68K code resource: configure this directory with the m68k Retro68 toolchain.
add_executable(TrackpadScroll init.c)
set_target_properties(TrackpadScroll PROPERTIES OUTPUT_NAME TrackpadScroll.flt LINK_FLAGS -Wl,--mac-flat)

if(REZ_INCLUDE_PATH)
    set(REZ_INCLUDE_FLAG -I${REZ_INCLUDE_PATH})
endif()

add_custom_command(OUTPUT "Trackpad Scroll.bin"
    COMMAND ${REZ} ${REZ_INCLUDE_FLAG} ${CMAKE_CURRENT_SOURCE_DIR}/init.r
            -o "Trackpad Scroll" --cc "Trackpad Scroll.bin" -t INIT -c TPsc
    DEPENDS TrackpadScroll ${CMAKE_CURRENT_SOURCE_DIR}/init.r
    VERBATIM)
add_custom_target(TrackpadScrollInit ALL DEPENDS "Trackpad Scroll.bin")
