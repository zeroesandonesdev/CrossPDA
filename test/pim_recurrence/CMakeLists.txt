# Repeat rules and occurrences (design D9); host-safe, like the store sources.
add_executable(PimRecurrenceTest RecurrenceTest.cpp ${REPO_ROOT}/lib/PimStore/src/PimRecurrence.cpp)
target_link_libraries(PimRecurrenceTest PRIVATE crosspoint_test_common GTest::gtest_main)
target_include_directories(PimRecurrenceTest PRIVATE ${REPO_ROOT}/lib/PimStore/include)
gtest_discover_tests(PimRecurrenceTest TEST_PREFIX "PimRecurrenceTest.")
