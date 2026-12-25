set(TESTNAME bluetoothagent)
set(SRC
    ut_${TESTNAME}.cpp
    ut_${TESTNAME}.h
    lipstickqmlpath_stub.cpp
    ${CMAKE_SOURCE_DIR}/src/bluetooth/bluetoothagent.cpp
    ${CMAKE_SOURCE_DIR}/src/utilities/closeeventeater.cpp
    ${CMAKE_SOURCE_DIR}/src/logging.cpp
    ${CMAKE_SOURCE_DIR}/tests/stubs/homewindow.cpp
    ${CMAKE_SOURCE_DIR}/src/homewindow.h
    ${CMAKE_SOURCE_DIR}/tests/stubs/stubbase.cpp
    ${CMAKE_SOURCE_DIR}/tests/stubs/bluezqt/agent.h
    ${CMAKE_SOURCE_DIR}/tests/stubs/bluezqt/adapter.h
    ${CMAKE_SOURCE_DIR}/tests/stubs/bluezqt/device.h
    ${CMAKE_SOURCE_DIR}/tests/stubs/bluezqt/manager.h
    ${CMAKE_SOURCE_DIR}/tests/stubs/bluezqt/pendingcall.h
    ${CMAKE_SOURCE_DIR}/tests/stubs/bluezqt/initmanagerjob.h
    ${CMAKE_SOURCE_DIR}/tests/stubs/bluezqt/request.h
)

add_executable(ut_${TESTNAME} ${SRC})
target_include_directories(ut_${TESTNAME} PRIVATE
    ${CMAKE_SOURCE_DIR}/tests/stubs
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/bluetooth
    ${CMAKE_SOURCE_DIR}/src/utilities
)
target_link_libraries(ut_${TESTNAME}
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::DBus
    Qt6::Test
)

add_test(ut_${TESTNAME} ut_${TESTNAME})
