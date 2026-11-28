cmake_minimum_required(VERSION 3.20)

project(volumectl LANGUAGES C)

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBPUSE REQUIRED IMPORTED_TARGET libpulse)
pkg_check_modules(LIBPIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)

add_library(LIBM INTERFACE)
target_link_libraries(LIBM INTERFACE m)

add_executable(volumectl volumectl.c common.c pulseaudio.c pipewire.c)

target_compile_options(volumectl PUBLIC -Wall -Wextra -Wpedantic)
target_link_libraries(volumectl PRIVATE PkgConfig::LIBPUSE
                                        PkgConfig::LIBPIPEWIRE
                                        LIBM)
