# Host-safe UI logic only; screens go in src/activities/pim/ (D2).
file(GLOB PIM_UI_SOURCES CONFIGURE_DEPENDS ${REPO_ROOT}/lib/PimUi/src/*.cpp)
add_executable(PimUiTest PimUiTest.cpp ${PIM_UI_SOURCES})
target_link_libraries(PimUiTest PRIVATE crosspoint_test_common GTest::gtest_main)
target_include_directories(PimUiTest PRIVATE ${REPO_ROOT}/lib/PimUi/include ${REPO_ROOT}/lib/PimUi/src)
gtest_discover_tests(PimUiTest TEST_PREFIX "PimUiTest.")
