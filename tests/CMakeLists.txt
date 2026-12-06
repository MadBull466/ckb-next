# Unit tests for the Corsair Darkstar support.
#
# Configure with -DWITH_TESTS=ON, build, then run:
#   ctest --test-dir build --output-on-failure
#
# The daemon tests compile the source file under test directly, replacing its
# dependencies (USB transport, locks, OS input) with strict recording fakes. The GUI
# tests use Qt Test with the offscreen platform, so no display is needed.
# Conventions, variants and limits: tests/README.md.

set(CKB_DAEMON_SRC "${CMAKE_SOURCE_DIR}/src/daemon")
set(CKB_GUI_SRC "${CMAKE_SOURCE_DIR}/src/gui")
find_package(Threads REQUIRED)

# Daemon tests
add_executable(test_device_bragi daemon/test_device_bragi.c)
add_executable(test_keymap_darkstar
    daemon/test_keymap_darkstar.c
    "${CKB_DAEMON_SRC}/keymap_patch.c")
add_executable(test_command daemon/test_command.c)

foreach (test test_device_bragi test_keymap_darkstar test_command)
    target_include_directories(
        ${test}
            PRIVATE
              "${CKB_DAEMON_SRC}"
              "${CMAKE_BINARY_DIR}"
              "${CMAKE_CURRENT_SOURCE_DIR}/daemon")
    set_target_properties(${test} PROPERTIES C_STANDARD 11)
    target_compile_options(
        ${test}
            PRIVATE
              "${CKB_NEXT_COMMON_COMPILE_FLAGS}"
              "${CKB_NEXT_EXTRA_C_FLAGS}")
    target_link_libraries(${test} PRIVATE Threads::Threads)
    add_test(NAME ${test} COMMAND ${test})
    # Each run takes well under a second; a hang fails the test instead of blocking ctest
    set_tests_properties(${test} PROPERTIES TIMEOUT 60)
endforeach ()

# GUI tests
if (WITH_GUI)
    find_package(QT NAMES ${QT_LIST} REQUIRED COMPONENTS Core)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Widgets Test)

    # Key map, default actions and the macro key editor
    add_executable(test_darkstar_gui
        gui/test_darkstar_gui.cpp
        gui/keyaction_stubs.cpp
        "${CKB_GUI_SRC}/keymap.cpp"
        "${CKB_GUI_SRC}/keyaction.cpp"
        "${CKB_GUI_SRC}/keyaction.h"
        "${CKB_GUI_SRC}/macrotablemodel.cpp"
        "${CKB_GUI_SRC}/macrotablemodel.h"
        "${CKB_GUI_SRC}/flowlayout.cpp"
        "${CKB_GUI_SRC}/flowlayout.h")

    # Gestures tab, driven by a fake device (gesturewidget.cpp is included by the test)
    add_executable(test_gesturewidget
        gui/test_gesturewidget.cpp
        gui/fake_kb.h
        "${CKB_GUI_SRC}/gesturewidget.h")

    foreach (test test_darkstar_gui test_gesturewidget)
        set_target_properties(${test} PROPERTIES AUTOMOC ON CXX_STANDARD 17)
        target_include_directories(
            ${test}
                PRIVATE
                  "${CKB_GUI_SRC}"
                  "${CMAKE_BINARY_DIR}"
                  "${CMAKE_CURRENT_SOURCE_DIR}/gui")
        target_compile_options(${test} PRIVATE "${CKB_NEXT_COMMON_COMPILE_FLAGS}")
        target_link_libraries(
            ${test}
                PRIVATE
                  Qt${QT_VERSION_MAJOR}::Core
                  Qt${QT_VERSION_MAJOR}::Gui
                  Qt${QT_VERSION_MAJOR}::Widgets
                  Qt${QT_VERSION_MAJOR}::Test)
        add_test(NAME ${test} COMMAND ${test})
        set_tests_properties(${test} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
    endforeach ()
endif ()
