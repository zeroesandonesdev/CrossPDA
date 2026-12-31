# Host-safe store sources only; device adapters live in src/device/ (D11).
file(GLOB PIM_STORE_SOURCES CONFIGURE_DEPENDS ${REPO_ROOT}/lib/PimStore/src/*.cpp)
add_executable(PimStoreTest PimStoreTest.cpp OrganiseTest.cpp RepeatStoreTest.cpp SearchTest.cpp PrivateTest.cpp BackupTest.cpp FixtureTest.cpp SyncTest.cpp ProjectsTest.cpp TidyTest.cpp EntryTest.cpp FileSystemTest.cpp IdsTest.cpp LogTest.cpp HostMemory.cpp MemoryFileSystem.cpp ${PIM_STORE_SOURCES})
target_compile_definitions(PimStoreTest PRIVATE PIM_FIXTURES_DIR="${REPO_ROOT}/test/pim_fixtures")
target_link_libraries(PimStoreTest PRIVATE crosspoint_test_common GTest::gtest_main)
target_include_directories(PimStoreTest PRIVATE ${REPO_ROOT}/lib/PimStore/include ${REPO_ROOT}/lib/PimStore/src)
gtest_discover_tests(PimStoreTest TEST_PREFIX "PimStoreTest.")
