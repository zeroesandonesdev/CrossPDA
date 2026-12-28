# Host-safe UI logic only; screens go in src/activities/pim/ (D2).
# PimUi builds on PimStore, so the store sources and its test doubles are linked too.
file(GLOB PIM_UI_SOURCES CONFIGURE_DEPENDS ${REPO_ROOT}/lib/PimUi/src/*.cpp)
file(GLOB PIM_STORE_SOURCES CONFIGURE_DEPENDS ${REPO_ROOT}/lib/PimStore/src/*.cpp)
add_executable(PimUiTest PimUiTest.cpp PimSettingsTest.cpp PimDateFormatTest.cpp PimFrameLayoutTest.cpp PimStatusStripTest.cpp PimRefreshPolicyTest.cpp PimHistoryTest.cpp PimButtonsTest.cpp PimLauncherTest.cpp PimNotebookPickerTest.cpp PimSettingsRowsTest.cpp PimMarkdownTest.cpp PimListTest.cpp PimNoteLayoutTest.cpp PimNoteEditTest.cpp PimTrashTest.cpp PimTaskListTest.cpp PimTaskEditTest.cpp PimTextEditTest.cpp PimLinksTest.cpp PimCategoriesTest.cpp PimCalendarTest.cpp PimCalendarDayTest.cpp PimCalendarWeekTest.cpp PimCalendarMonthTest.cpp PimEventEditTest.cpp PimContactsTest.cpp PimSearchResultsTest.cpp PimStyledEditTest.cpp PimStyledDocTest.cpp PimWordsTest.cpp PimAgendaTest.cpp PimAgendaPagesTest.cpp PimReadingLogTest.cpp PimWeatherTest.cpp PimWeatherViewTest.cpp PimTimeZoneTest.cpp PimClockTest.cpp PimWakeTest.cpp PimEventTimeTest.cpp PimPinTest.cpp PimCalculatorTest.cpp PimHighlightsTest.cpp PimClipboardTest.cpp PimFieldEntryTest.cpp PimDatePickerTest.cpp PimViewPagesTest.cpp PimShareTest.cpp PimViewSelectionTest.cpp PimBooksTest.cpp PimReadingMenuTest.cpp PimImportTest.cpp PimExportTest.cpp PimSampleDataTest.cpp PimProjectsTest.cpp
  ${REPO_ROOT}/test/pim_store/HostMemory.cpp ${REPO_ROOT}/test/pim_store/MemoryFileSystem.cpp
  ${PIM_UI_SOURCES} ${PIM_STORE_SOURCES})
# ArduinoJson 7.4.2 as pinned in platformio.ini, headers only (the same
# declaration as the other tests that use it; the first one wins).
FetchContent_Declare(arduinojson GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git GIT_TAG v7.4.2
                     SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(arduinojson)
target_include_directories(PimUiTest SYSTEM PRIVATE ${arduinojson_SOURCE_DIR}/src)
# CROSSPDA_DEV_WEATHER: shiftForecastToDate is built only with it.
target_compile_definitions(PimUiTest PRIVATE PIM_WEATHER_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/weather"
  PIM_FIXTURES_DIR="${REPO_ROOT}/test/pim_fixtures"
  PIM_IMPORT_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/import"
  PIM_TIMEZONES_SOURCE="${REPO_ROOT}/src/util/Timezones.cpp"
  CROSSPDA_DEV_WEATHER=1)
target_link_libraries(PimUiTest PRIVATE crosspoint_test_common GTest::gtest_main)
target_include_directories(PimUiTest PRIVATE ${REPO_ROOT}/lib/PimUi/include ${REPO_ROOT}/lib/PimUi/src
  ${REPO_ROOT}/lib/PimStore/include ${REPO_ROOT}/lib/PimStore/src)
gtest_discover_tests(PimUiTest TEST_PREFIX "PimUiTest.")
