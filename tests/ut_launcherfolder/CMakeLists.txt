set(TESTNAME launcherfolder)
set(SRC
    ut_${TESTNAME}.cpp
    ut_${TESTNAME}.h
    ../stubs/stubbase.cpp)

add_executable(ut_${TESTNAME} ${SRC})
add_dependencies(ut_${TESTNAME} lipstick-qt6)

if(CONTENTACTION_FOUND)
    target_link_libraries(ut_${TESTNAME} PUBLIC PkgConfig::CONTENTACTION)
endif()

target_link_libraries(ut_${TESTNAME} PUBLIC
    Qt6::Core
    Qt6::Quick
    Qt6::DBus
    Qt6::Sql
    Qt6::WaylandCompositor
    Qt6::Test
    PkgConfig::DBUS
    PkgConfig::MLITE
    PkgConfig::SYSTEMSETTINGS
    lipstick-qt6
)

add_test(ut_${TESTNAME} ut_${TESTNAME})
