cmake_minimum_required(VERSION 3.7)

set(PLUGIN_NAME "dcc-fcitx5configtool")

project(${PLUGIN_NAME})

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_CXX_FLAGS "-g -Wall")

# 增加安全编译参数
ADD_DEFINITIONS("-fstack-protector-strong -D_FORTIFY_SOURCE=2 -z noexecstack -pie -fPIC -z lazy")

find_package(Qt6 COMPONENTS Core Gui DBus LinguistTools Qml REQUIRED)
find_package(DdeControlCenter REQUIRED)
find_package(Dtk6 COMPONENTS Core REQUIRED)
find_package(Fcitx5Qt6DBusAddons REQUIRED)
find_package(PkgConfig REQUIRED)
find_package(PolkitQt6-1 REQUIRED)
pkg_check_modules(ICU REQUIRED icu-uc icu-i18n)


set(DccFcitx5configtool_Name fcitx5configtool)
file(GLOB_RECURSE DccFcitx5configtool_SRCS
        "operation/qrc/*.qrc"
        "keyboard-layout/operation/qrc/*.qrc"
        "*.cpp"
        "*.h"
        "*.qml"
        "*.js"
        "private/*.h"
        "operation/*.cpp"
        "operation/*.h"
        "keyboard-layout/operation/*.cpp"
        "keyboard-layout/operation/*.h"
        "keyboard-layout/qml/*.qml"
)
list(FILTER DccFcitx5configtool_SRCS EXCLUDE REGEX "/tests/")

add_library(${DccFcitx5configtool_Name} MODULE
        ${DccFcitx5configtool_SRCS}
)

target_include_directories(${DccFcitx5configtool_Name} PUBLIC
    Dde::Control-Center
    keyboard-layout/operation
    ${ICU_INCLUDE_DIRS}
)

set(DccFcitx5configtool_Libraries
        Qt6::DBus
        Qt6::Gui
        Qt6::Qml
        Dtk6::Core
        Dde::Control-Center
        Fcitx5Qt6::DBusAddons
        Fcitx5::Utils
        PolkitQt6-1::Agent
        ${ICU_LIBRARIES}
)

target_link_libraries(${DccFcitx5configtool_Name} PRIVATE
        ${DccFcitx5configtool_Libraries}
)

dcc_install_plugin(NAME ${DccFcitx5configtool_Name} TARGET ${DccFcitx5configtool_Name})
file(GLOB_RECURSE DccFcitx5configtool_TRANSLATION_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
list(APPEND DccFcitx5configtool_TRANSLATION_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/GenericConfigPage.qml")
dcc_handle_plugin_translation(NAME ${DccFcitx5configtool_Name}
    SOURCE_FILES ${DccFcitx5configtool_TRANSLATION_SOURCES})

if (ENABLE_TEST)
    find_package(Qt6 COMPONENTS Test REQUIRED)
    enable_testing()
    add_executable(configvariantutil_test
        tests/configvariantutil_test.cpp
        operation/configvariantutil.cpp
        operation/fcitx5font.cpp
    )
    target_link_libraries(configvariantutil_test PRIVATE Qt6::Core Qt6::Gui Qt6::DBus Qt6::Test)
    add_test(NAME configvariantutil_test COMMAND configvariantutil_test)
endif()
