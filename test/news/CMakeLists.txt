# The built-in News app's feed, article and EPUB code (lib/News), checked
# against JSON written by plugins/news/news-core.js
# (test/news_plugin/make-goldens.js), so the plugin and the app agree.
file(GLOB NEWS_SOURCES CONFIGURE_DEPENDS ${REPO_ROOT}/lib/News/src/*.cpp)
add_executable(NewsTest NewsTest.cpp NewsStoreTest.cpp NewsLibraryTest.cpp ${REPO_ROOT}/test/pim_store/HostMemory.cpp ${NEWS_SOURCES})
# ArduinoJson 7.4.2 as pinned in platformio.ini, headers only (the same
# declaration as the other tests that use it; the first one wins).
FetchContent_Declare(arduinojson GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git GIT_TAG v7.4.2
                     SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(arduinojson)
target_include_directories(NewsTest SYSTEM PRIVATE ${arduinojson_SOURCE_DIR}/src)
target_include_directories(NewsTest PRIVATE ${REPO_ROOT}/lib/News/include ${REPO_ROOT}/lib/PimStore/include)
# Golden strings pass ArduinoJson's default 64 KB string limit.
target_compile_definitions(NewsTest PRIVATE NEWS_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
  NEWS_FIXTURE_DIR="${REPO_ROOT}/test/news_plugin/fixtures" ARDUINOJSON_STRING_LENGTH_SIZE=4)
target_link_libraries(NewsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(NewsTest TEST_PREFIX "NewsTest.")

# A C++-written EPUB must open with a standard zip reader and hold the same
# files as the plugin's.
add_executable(NewsSampleEpub NewsSampleEpub.cpp ${REPO_ROOT}/test/pim_store/HostMemory.cpp ${NEWS_SOURCES})
target_include_directories(NewsSampleEpub SYSTEM PRIVATE ${arduinojson_SOURCE_DIR}/src)
target_include_directories(NewsSampleEpub PRIVATE ${REPO_ROOT}/lib/News/include ${REPO_ROOT}/lib/PimStore/include)
target_compile_definitions(NewsSampleEpub PRIVATE NEWS_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
  ARDUINOJSON_STRING_LENGTH_SIZE=4)
target_link_libraries(NewsSampleEpub PRIVATE crosspoint_test_common)
set(NEWS_SAMPLE_EPUB ${CMAKE_CURRENT_BINARY_DIR}/news-cpp-sample.epub)
add_test(NAME NewsSampleEpubWrite COMMAND NewsSampleEpub ${NEWS_SAMPLE_EPUB})
set_tests_properties(NewsSampleEpubWrite PROPERTIES FIXTURES_SETUP news_sample_epub)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME NewsSampleEpubUnzip COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_epub_zip.py
  ${NEWS_SAMPLE_EPUB} ${CMAKE_CURRENT_SOURCE_DIR}/golden/epub.json)
set_tests_properties(NewsSampleEpubUnzip PROPERTIES FIXTURES_REQUIRED news_sample_epub)

# The goldens must not depend on the time zone the script runs in: written
# again under three zones, each must equal the committed files.
find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
  add_test(NAME NewsGoldensTimeZones COMMAND ${CMAKE_COMMAND} -DNODE=${NODE_EXECUTABLE}
    -DSCRIPT=${REPO_ROOT}/test/news_plugin/make-goldens.js -DGOLDEN=${CMAKE_CURRENT_SOURCE_DIR}/golden
    -DOUT=${CMAKE_CURRENT_BINARY_DIR}/goldens-tz -P ${CMAKE_CURRENT_SOURCE_DIR}/check_goldens.cmake)
else()
  message(STATUS "node not found: NewsGoldensTimeZones skipped")
endif()

# The device's ArduinoJson (32-bit) has 2-byte slot ids: 65,535 slots per
# document. Built with the same limit, a full index must still load and
# save, and a larger one must fail loudly, never lose entries.
add_executable(NewsSlotTest NewsSlotTest.cpp ${REPO_ROOT}/test/pim_store/HostMemory.cpp ${NEWS_SOURCES})
target_include_directories(NewsSlotTest SYSTEM PRIVATE ${arduinojson_SOURCE_DIR}/src)
target_include_directories(NewsSlotTest PRIVATE ${REPO_ROOT}/lib/News/include ${REPO_ROOT}/lib/PimStore/include)
target_compile_definitions(NewsSlotTest PRIVATE ARDUINOJSON_SLOT_ID_SIZE=2 ARDUINOJSON_STRING_LENGTH_SIZE=2)
target_link_libraries(NewsSlotTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(NewsSlotTest TEST_PREFIX "NewsSlotTest.")
