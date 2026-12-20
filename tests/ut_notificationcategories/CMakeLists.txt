set(TESTNAME notificationcategories)
set(SRC
    ut_${TESTNAME}.cpp
    ${CMAKE_SOURCE_DIR}/src/notifications/categorydefinitionstore.cpp)

add_executable(ut_${TESTNAME} ${SRC})
target_compile_definitions(ut_${TESTNAME} PRIVATE
    CATEGORIES_DIR="${CMAKE_SOURCE_DIR}/src/notificationcategories/")
target_link_libraries(ut_${TESTNAME}
    Qt6::Core
    Qt6::Test
)

add_test(ut_${TESTNAME} ut_${TESTNAME})

# lipstick reads the files directly from share/lipstick/notificationcategories
add_test(NAME notificationcategories_install
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/check-install.sh ${CMAKE_BINARY_DIR} ${CMAKE_CURRENT_BINARY_DIR}/install
        ${CMAKE_INSTALL_FULL_DATADIR}/lipstick/notificationcategories)
