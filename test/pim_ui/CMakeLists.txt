# Host-safe UI logic only; screens go in src/activities/pim/ (D2).
# PimUi builds on PimStore, so the store sources and its test doubles are linked too.
file(GLOB PIM_UI_SOURCES CONFIGURE_DEPENDS ${REPO_ROOT}/lib/PimUi/src/*.cpp)
file(GLOB PIM_STORE_SOURCES CONFIGURE_DEPENDS ${REPO_ROOT}/lib/PimStore/src/*.cpp)
add_executable(PimUiTest PimUiTest.cpp PimSettingsTest.cpp PimDateFormatTest.cpp PimFrameLayoutTest.cpp PimStatusStripTest.cpp PimRefreshPolicyTest.cpp PimHistoryTest.cpp PimButtonsTest.cpp PimLauncherTest.cpp PimNotebookPickerTest.cpp PimSettingsRowsTest.cpp PimMarkdownTest.cpp PimListTest.cpp PimNoteLayoutTest.cpp PimNoteEditTest.cpp PimTrashTest.cpp PimTaskListTest.cpp PimTaskEditTest.cpp PimTextEditTest.cpp PimLinksTest.cpp PimCategoriesTest.cpp PimCalendarTest.cpp PimCalendarDayTest.cpp PimCalendarWeekTest.cpp PimCalendarMonthTest.cpp PimEventEditTest.cpp PimContactsTest.cpp PimSearchResultsTest.cpp PimTemplatesTest.cpp PimStyledEditTest.cpp PimStyledDocTest.cpp PimWordsTest.cpp PimTimelineTest.cpp PimTodayTest.cpp
  ${REPO_ROOT}/test/pim_store/HostMemory.cpp ${REPO_ROOT}/test/pim_store/MemoryFileSystem.cpp
  ${PIM_UI_SOURCES} ${PIM_STORE_SOURCES})
target_link_libraries(PimUiTest PRIVATE crosspoint_test_common GTest::gtest_main)
target_include_directories(PimUiTest PRIVATE ${REPO_ROOT}/lib/PimUi/include ${REPO_ROOT}/lib/PimUi/src
  ${REPO_ROOT}/lib/PimStore/include ${REPO_ROOT}/lib/PimStore/src)
gtest_discover_tests(PimUiTest TEST_PREFIX "PimUiTest.")
