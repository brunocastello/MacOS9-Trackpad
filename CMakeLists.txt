cmake_minimum_required(VERSION 3.13)
project(TrackpadSpeed C)
set(CMAKE_C_STANDARD 99)
add_compile_options(-Wno-multichar -Wall)
add_application(TrackpadSpeed main.c TYPE "APPL" CREATOR "TPsp")
# The Cursor Device Manager calls are glue code on PowerPC, not InterfaceLib exports.
target_link_libraries(TrackpadSpeed /tmp/InterfacesAndLibraries/Libraries/PPCLibraries/CursorDevicesGlue.o)

# ---- stage 1: the USB class driver (file type 'ndrv', creator 'usbd', for the Extensions folder) ----
add_library(TrackpadDriverLib SHARED stage1/driver.c)
set_target_properties(TrackpadDriverLib PROPERTIES
    LINK_FLAGS "-Wl,-bE:${CMAKE_CURRENT_SOURCE_DIR}/stage1/driver.exp"
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/stage1/driver.exp")
target_link_libraries(TrackpadDriverLib /tmp/InterfacesAndLibraries/Libraries/PPCLibraries/CursorDevicesGlue.o InterfaceLib)
add_custom_command(OUTPUT TrackpadDriver.pef
    COMMAND ${MAKE_PEF} libTrackpadDriverLib.so -o TrackpadDriver.pef
    DEPENDS TrackpadDriverLib)
if(REZ_INCLUDE_PATH)
    set(REZ_INCLUDE_FLAG -I${REZ_INCLUDE_PATH})
endif()
add_custom_command(OUTPUT "Trackpad Driver.bin"
    COMMAND ${REZ} ${REZ_FLAGS} ${CMAKE_CURRENT_SOURCE_DIR}/stage1/driver.r ${REZ_INCLUDE_FLAG}
            -o "Trackpad Driver" --cc "Trackpad Driver.bin" -t "ndrv" -c "usbd" --data TrackpadDriver.pef
    DEPENDS TrackpadDriver.pef ${CMAKE_CURRENT_SOURCE_DIR}/stage1/driver.r
    VERBATIM)
add_custom_target(TrackpadDriver ALL DEPENDS "Trackpad Driver.bin")

add_application(TrackpadLog stage1/logger.c TYPE "APPL" CREATOR "TPlg")
add_application(ScrollProbe scroll/viewer.c TYPE "APPL" CREATOR "TPsv")
target_link_libraries(TrackpadLog /tmp/InterfacesAndLibraries/Libraries/PPCLibraries/CursorDevicesGlue.o)
