set(TESTNAME lipstickinputdevices)
set(SRC
    ut_${TESTNAME}.cpp
    ut_${TESTNAME}.h)

pkg_check_modules(WAYLAND_CLIENT wayland-client REQUIRED IMPORTED_TARGET)

add_executable(ut_${TESTNAME} ${SRC})
add_dependencies(ut_${TESTNAME} lipstick-qt6)
target_link_libraries(ut_${TESTNAME}
    Qt6::Core
    Qt6::Gui
    Qt6::WaylandCompositor
    Qt6::Test
    PkgConfig::WAYLAND_CLIENT
    PkgConfig::WAYLAND_SERVER
    lipstick-qt6
)

add_test(ut_${TESTNAME} ut_${TESTNAME})
