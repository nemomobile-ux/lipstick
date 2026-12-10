set(TESTNAME launcheritem)
set(SRC
    ut_${TESTNAME}.cpp
    ut_${TESTNAME}.h)

add_executable(ut_${TESTNAME} ${SRC})
add_dependencies(ut_${TESTNAME} lipstick-qt6)
target_link_libraries(ut_${TESTNAME}
    Qt6::Core
    Qt6::Quick
    Qt6::DBus
    Qt6::WaylandCompositor
    Qt6::Test
    PkgConfig::MLITE
    lipstick-qt6
)

add_test(ut_${TESTNAME} ut_${TESTNAME})
