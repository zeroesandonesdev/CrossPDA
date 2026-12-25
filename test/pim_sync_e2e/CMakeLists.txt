# The C++ device session over plain TCP, for the Kotlin hub's end-to-end test
# (hub-sync task 8.4: hub/shared/src/jvmTest/.../PimSyncE2eTest.kt runs it).
# Host-only, POSIX sockets, no TLS: the portable crypto backend is enough.
file(GLOB E2E_SYNC_SOURCES CONFIGURE_DEPENDS ${REPO_ROOT}/lib/PimSync/src/*.cpp)
file(GLOB E2E_STORE_SOURCES CONFIGURE_DEPENDS ${REPO_ROOT}/lib/PimStore/src/*.cpp)
add_executable(PimSyncE2eDevice E2eDevice.cpp
  ${REPO_ROOT}/test/pim_store/HostMemory.cpp ${REPO_ROOT}/test/pim_store/MemoryFileSystem.cpp
  ${E2E_SYNC_SOURCES} ${E2E_STORE_SOURCES})
target_link_libraries(PimSyncE2eDevice PRIVATE crosspoint_test_common)
target_include_directories(PimSyncE2eDevice PRIVATE ${REPO_ROOT}/lib/PimSync/include ${REPO_ROOT}/lib/PimStore/include
  ${REPO_ROOT}/lib/PimStore/src ${REPO_ROOT}/test/pim_store)
