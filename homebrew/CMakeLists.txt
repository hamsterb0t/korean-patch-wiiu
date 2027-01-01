# Wii U Korean system patch installer (Aroma .wuhb)
#
#   cmake -S homebrew -B homebrew/build -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/WiiU.cmake
#   cmake --build homebrew/build
# or with devkitPro's wrapper:  /opt/devkitpro/portlibs/wiiu/bin/powerpc-eabi-cmake -S homebrew -B homebrew/build
#
# Needs (devkitPro pacman): wiiu-dev (wut, wut-tools, wiiu-cmake), ppc-zlib; libmocha from
# wiiu-env/libmocha (`make install` puts it into $DEVKITPRO/wut/usr). See README.md.
cmake_minimum_required(VERSION 3.13)
# CXX: libmocha is C++ (std::mutex etc.), so the final link has to pull in libstdc++
project(kopatch C CXX)

if(NOT COMMAND wut_create_rpx)
    message(FATAL_ERROR "wut CMake helpers not found: configure with -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/WiiU.cmake "
                        "or the powerpc-eabi-cmake wrapper (package wiiu-cmake).")
endif()

set(KOPATCH_APP_NAME "Korean Patch" CACHE STRING "Name shown in the Wii U Menu / Aroma")
set(KOPATCH_APP_SHORTNAME "kopatch" CACHE STRING "Short name")
set(KOPATCH_APP_AUTHOR "hamsterb0t" CACHE STRING "Author field")
set(KOPATCH_ICON "${CMAKE_CURRENT_SOURCE_DIR}/icons/installer.png" CACHE FILEPATH "128x128 icon (png/jpg/tga)")

file(GLOB APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../engine/src/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../engine/net/*.c)
if(NOT ENGINE_SOURCES)
    message(FATAL_ERROR "engine/src/*.c not found: the installer links the kopatch engine (engine/).")
endif()
# The engine's PC command line front-end (if any) has its own main(); keep it out.
list(FILTER ENGINE_SOURCES EXCLUDE REGEX ".*/(cli|main)[^/]*\\.c$")

add_executable(kopatch ${APP_SOURCES} ${ENGINE_SOURCES})
target_include_directories(kopatch PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../engine/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../engine/net)
target_compile_options(kopatch PRIVATE $<$<COMPILE_LANGUAGE:C>:-std=gnu11> $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17> -O2 -Wall -Wextra)

# libmocha installs into $DEVKITPRO/wut/usr (not on the default search path)
if(DEFINED ENV{DEVKITPRO})
    set(WUT_USR "$ENV{DEVKITPRO}/wut/usr")
else()
    set(WUT_USR "/opt/devkitpro/wut/usr")
endif()
target_include_directories(kopatch PRIVATE ${WUT_USR}/include)
target_link_directories(kopatch PRIVATE ${WUT_USR}/lib)

find_package(ZLIB REQUIRED) # ppc-zlib (devkitPro portlibs)
target_link_libraries(kopatch PRIVATE mocha ZLIB::ZLIB)
# link with the C++ driver so that libmocha's C++ runtime references resolve
set_target_properties(kopatch PROPERTIES LINKER_LANGUAGE CXX)

wut_create_rpx(kopatch)

if(KOPATCH_ICON)
    wut_create_wuhb(kopatch
        NAME "${KOPATCH_APP_NAME}"
        SHORTNAME "${KOPATCH_APP_SHORTNAME}"
        AUTHOR "${KOPATCH_APP_AUTHOR}"
        ICON "${KOPATCH_ICON}")
else()
    wut_create_wuhb(kopatch
        NAME "${KOPATCH_APP_NAME}"
        SHORTNAME "${KOPATCH_APP_SHORTNAME}"
        AUTHOR "${KOPATCH_APP_AUTHOR}")
endif()
