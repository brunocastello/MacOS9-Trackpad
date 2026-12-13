cmake_minimum_required(VERSION 3.13)
project(TrackpadSpeed C)
set(CMAKE_C_STANDARD 99)
add_compile_options(-Wno-multichar -Wall)
# ---- the USB class driver (file type 'ndrv', creator 'usbd', for the Extensions folder) ----
# hook_blob.inc, the 68K scrolling code as bytes, is made by the build before this is configured
add_library(TrackpadDriverLib SHARED driver/driver.c)
target_include_directories(TrackpadDriverLib PRIVATE ${HOOK_DIR})
set_target_properties(TrackpadDriverLib PROPERTIES
    LINK_FLAGS "-Wl,-bE:${CMAKE_CURRENT_SOURCE_DIR}/driver/driver.exp"
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/driver/driver.exp")
target_link_libraries(TrackpadDriverLib /tmp/InterfacesAndLibraries/Libraries/PPCLibraries/CursorDevicesGlue.o InterfaceLib)
add_custom_command(OUTPUT TrackpadDriver.pef
    COMMAND ${MAKE_PEF} libTrackpadDriverLib.so -o TrackpadDriver.pef
    DEPENDS TrackpadDriverLib)
if(REZ_INCLUDE_PATH)
    set(REZ_INCLUDE_FLAG -I${REZ_INCLUDE_PATH})
endif()
add_custom_command(OUTPUT "Trackpad Driver.bin"
    COMMAND ${REZ} ${REZ_FLAGS} ${CMAKE_CURRENT_SOURCE_DIR}/driver/driver.r
            ${CMAKE_CURRENT_SOURCE_DIR}/driver/icon.r ${REZ_INCLUDE_FLAG}
            -o "Trackpad Driver" --cc "Trackpad Driver.bin" -t "ndrv" -c "usbd" --data TrackpadDriver.pef
    DEPENDS TrackpadDriver.pef ${CMAKE_CURRENT_SOURCE_DIR}/driver/driver.r ${CMAKE_CURRENT_SOURCE_DIR}/driver/icon.r
    VERBATIM)
add_custom_target(TrackpadDriver ALL DEPENDS "Trackpad Driver.bin")

add_application(TrackpadLog driver/logger.c TYPE "APPL" CREATOR "TPlg")
target_link_libraries(TrackpadLog /tmp/InterfacesAndLibraries/Libraries/PPCLibraries/CursorDevicesGlue.o)

# ---- the control panel (file type 'APPC', for the Control Panels folder) ----
add_application(TrackpadGestures panel/panel.c panel/icon.r TYPE "APPC" CREATOR "TPcp")
target_include_directories(TrackpadGestures PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/driver)
target_link_libraries(TrackpadGestures /tmp/InterfacesAndLibraries/Libraries/PPCLibraries/CursorDevicesGlue.o AppearanceLib)
