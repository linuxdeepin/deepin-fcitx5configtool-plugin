set(BIN_NAME dcc-fcitx5configtool-exec)

include(GNUInstallDirs)
set(HELPER_TRANSLATION_INSTALL_DIR
    "${CMAKE_INSTALL_DATADIR}/${BIN_NAME}/translations")

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets DBus LinguistTools)
find_package(Dtk6 REQUIRED COMPONENTS Core Gui Widget)
find_package(Fcitx5Qt6DBusAddons REQUIRED)
find_package(Fcitx5Qt6WidgetsAddons REQUIRED)
if (NOT TARGET Fcitx5Qt6::gui-wrapper)
    message(FATAL_ERROR "Fcitx5Qt6WidgetsAddons did not provide the Qt GUI wrapper target")
endif()
get_target_property(FCITX5_QT6_GUI_WRAPPER_PATH
    Fcitx5Qt6::gui-wrapper IMPORTED_LOCATION)
if (NOT FCITX5_QT6_GUI_WRAPPER_PATH)
    message(FATAL_ERROR "Unable to determine the Fcitx5 Qt6 GUI wrapper path")
endif()
find_path(FCITX5QT_WIDGETS_ADDONS_INCLUDE_DIR fcitxqtkeysequencewidget.h
    PATH_SUFFIXES Fcitx5Qt6/Fcitx5QtWidgetsAddons REQUIRED)

add_executable(${BIN_NAME}
    main.cpp
    configdialog.cpp
    configdialog.h
)
target_link_libraries(${BIN_NAME} PRIVATE
    Fcitx5Qt6::WidgetsAddons
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::DBus
    Dtk6::Core Dtk6::Gui Dtk6::Widget Fcitx5Qt6::DBusAddons)
target_include_directories(${BIN_NAME} PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR} ${FCITX5QT_WIDGETS_ADDONS_INCLUDE_DIR})
target_compile_definitions(${BIN_NAME} PRIVATE
    FCITX5_QT6_GUI_WRAPPER_PATH="${FCITX5_QT6_GUI_WRAPPER_PATH}")
install(TARGETS ${BIN_NAME} RUNTIME DESTINATION ${CONFIGTOOL_EXEC_DIR})

# The helper is a separate process and owns its own translation catalog.
file(GLOB HELPER_TRANSLATION_TS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/translations/*.ts")
qt_add_translation(HELPER_TRANSLATION_QM ${HELPER_TRANSLATION_TS})
add_custom_target(${BIN_NAME}_translations ALL DEPENDS ${HELPER_TRANSLATION_QM})
# DApplication::loadTranslator() looks up catalogs using the application name.
# Keep the existing TS sources, but install their QM catalogs under the helper
# executable's application-name prefix.
foreach(HELPER_QM IN LISTS HELPER_TRANSLATION_QM)
    get_filename_component(HELPER_QM_NAME "${HELPER_QM}" NAME)
    string(REGEX REPLACE "^fcitx5configtool-exec" "${BIN_NAME}" HELPER_QM_INSTALL_NAME "${HELPER_QM_NAME}")
    install(FILES "${HELPER_QM}"
        DESTINATION "${HELPER_TRANSLATION_INSTALL_DIR}"
        RENAME "${HELPER_QM_INSTALL_NAME}")
endforeach()

if (ENABLE_TEST)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt6_generate_moc(configdialog.cpp "${CMAKE_CURRENT_BINARY_DIR}/test-moc/configdialog.moc")
    # qt6_generate_moc disables AUTOMOC on its input; the production target
    # still needs CMake to generate its own configdialog.moc.
    set_source_files_properties(configdialog.cpp PROPERTIES SKIP_AUTOMOC OFF)
    add_executable(configdialog_test
        tests/configdialog_test.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/test-moc/configdialog.moc")
    target_compile_definitions(configdialog_test PRIVATE FCITX_CONFIG_DIALOG_TEST)
    target_include_directories(configdialog_test PRIVATE
        "${CMAKE_CURRENT_BINARY_DIR}/test-moc" ${FCITX5QT_WIDGETS_ADDONS_INCLUDE_DIR})
    target_link_libraries(configdialog_test PRIVATE
        Qt6::Core Qt6::Gui Qt6::Widgets Qt6::DBus Qt6::Test
        Fcitx5Qt6::WidgetsAddons Fcitx5Qt6::DBusAddons Fcitx5::Utils)
    add_test(NAME configdialog_test COMMAND configdialog_test)
    set_tests_properties(configdialog_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
