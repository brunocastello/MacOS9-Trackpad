cmake_minimum_required(VERSION 3.16)
project(ScrollProbe C)

# 68K: configure this directory with the m68k Retro68 toolchain.
# The hooks are a flat code resource that the application carries and loads itself.
add_executable(ScrollHook hook.c)
set_target_properties(ScrollHook PROPERTIES OUTPUT_NAME ScrollHook.flt LINK_FLAGS -Wl,--mac-flat)

add_application(TrackpadScroll viewer.c hook.r TYPE "APPL" CREATOR "TPsv")
add_dependencies(TrackpadScroll ScrollHook)
