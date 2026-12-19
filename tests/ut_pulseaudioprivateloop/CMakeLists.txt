add_executable(ut_pulseaudioprivateloop ut_pulseaudioprivateloop.cpp)
target_link_libraries(ut_pulseaudioprivateloop
    Qt6::Core
    Qt6::Test
    PkgConfig::PULSE
)

add_test(ut_pulseaudioprivateloop ut_pulseaudioprivateloop)
