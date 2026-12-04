cmake_minimum_required(VERSION 3.5)

# 仙剑奇侠传 (SDLPAL) port skeleton.
# Layout mirrors duke3d-go / openlara so this folder can be dropped straight
# into the retro-go repo root later, with no CMake changes.

set(COMPONENTS "main retro-go pal app_trace bootloader esptool_py")
set(RG_ENABLE_NETWORKING 0)

include(../base.cmake)
project(pal-go)
