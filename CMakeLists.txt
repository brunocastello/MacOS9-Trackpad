cmake_minimum_required(VERSION 3.13)
project(TrackpadSpeed C)
set(CMAKE_C_STANDARD 99)
add_compile_options(-Wno-multichar -Wall)
add_application(TrackpadSpeed main.c TYPE "APPL" CREATOR "TPsp")
# The Cursor Device Manager calls are glue code on PowerPC, not InterfaceLib exports.
target_link_libraries(TrackpadSpeed /tmp/InterfacesAndLibraries/Libraries/PPCLibraries/CursorDevicesGlue.o)
