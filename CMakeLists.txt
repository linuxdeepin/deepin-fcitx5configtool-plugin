cmake_minimum_required(VERSION 3.16 FATAL_ERROR)

set(CMAKE_DISABLE_IN_SOURCE_BUILD ON)
set(CMAKE_DISABLE_SOURCE_CHANGES ON)

if ("${CMAKE_BINARY_DIR}" STREQUAL "${CMAKE_SOURCE_DIR}")
  message(FATAL_ERROR "In-source builds are disabled.
    Please create a subfolder and use `cmake ..` inside it.
    NOTE: cmake will now create CMakeCache.txt and CMakeFiles/*.
          You must delete them, or cmake will refuse to work.")
endif()

project(fcitx5-configtool VERSION 5.1.2)

option(ENABLE_CONFIG_QT "Enable fcitx5-config-qt" On)
option(ENABLE_TEST "Enable test" Off)
if (ENABLE_TEST)
    enable_testing()
endif()
option(BUILD_UOS "Build for UOS (use UOS Sogou IM)" Off)
if (BUILD_UOS)
    add_definitions(-DBUILD_UOS)
    message("   >>> Build for UOS: Sogou IM = com.sogou.ime.ng.fcitx5.uos")
else()
    message("   >>> Build for Deepin: Sogou IM = com.sogou.ime.ng.fcitx5.deepin")
endif()
add_definitions(-DTRANSLATION_DOMAIN=\"org.fcitx.fcitx5.kcm\")
add_definitions(-DFCITX_GETTEXT_DOMAIN=\"deepin-fcitx5-configtool\")
add_definitions(-DQT_NO_KEYWORDS)

set(QT_DESIRED_VERSION 6)
set(DTK_VERSION_MAJOR 6)

find_package(Fcitx5Core 5.0.4 REQUIRED)
find_package(Fcitx5Config REQUIRED)

include("${FCITX_INSTALL_CMAKECONFIG_DIR}/Fcitx5Utils/Fcitx5CompilerSettings.cmake")

find_package(PkgConfig REQUIRED)
find_package(Gettext REQUIRED)

add_subdirectory(src)
