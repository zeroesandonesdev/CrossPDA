# Device sync library (lib/PimSync) on the store and its test doubles. The
# host runs the firmware's crypto file (src/device/PimSyncCrypto.cpp) on
# mbedTLS 3.6.6, the version ESP-IDF ships, fetched and built with a minimal
# config (mbedtls_host_config.h). Only the host tests fetch it.
FetchContent_Declare(
  mbedtls
  URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.6/mbedtls-3.6.6.tar.bz2
  URL_HASH SHA256=8fb65fae8dcae5840f793c0a334860a411f884cc537ea290ce1c52bb64ca007a
  EXCLUDE_FROM_ALL)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(GEN_FILES OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(MBEDTLS_CONFIG_FILE "${CMAKE_CURRENT_SOURCE_DIR}/mbedtls_host_config.h" CACHE FILEPATH "" FORCE)
FetchContent_MakeAvailable(mbedtls)

file(GLOB PIM_SYNC_SOURCES CONFIGURE_DEPENDS ${REPO_ROOT}/lib/PimSync/src/*.cpp)
file(GLOB PIM_STORE_SOURCES CONFIGURE_DEPENDS ${REPO_ROOT}/lib/PimStore/src/*.cpp)
add_executable(PimSyncTest WireTest.cpp PairingTest.cpp SessionTest.cpp JobLogicTest.cpp WaitTest.cpp WaitCycleTest.cpp
  BackgroundTest.cpp
  ${REPO_ROOT}/lib/PimSync/src/device/PimSyncCrypto.cpp
  ${REPO_ROOT}/test/pim_store/HostMemory.cpp ${REPO_ROOT}/test/pim_store/MemoryFileSystem.cpp
  ${PIM_SYNC_SOURCES} ${PIM_STORE_SOURCES})
target_compile_definitions(PimSyncTest PRIVATE PIM_FIXTURES_DIR="${REPO_ROOT}/test/pim_fixtures" PIM_SYNC_MBEDTLS=1)
target_link_libraries(PimSyncTest PRIVATE crosspoint_test_common GTest::gtest_main mbedcrypto)
target_include_directories(PimSyncTest PRIVATE ${REPO_ROOT}/lib/PimSync/include ${REPO_ROOT}/lib/PimStore/include
  ${REPO_ROOT}/lib/PimStore/src ${REPO_ROOT}/test/pim_store)
gtest_discover_tests(PimSyncTest TEST_PREFIX "PimSyncTest.")
