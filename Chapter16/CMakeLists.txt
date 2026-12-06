# Output to bin/Chapter16/
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/../bin/Chapter16)

# Every Chapter 16 example uses <print>, so the chapter needs GCC 14 or Clang 18.
# The *_test.cpp files need GoogleTest (and two of them GoogleMock), which the
# root CMakeLists.txt finds or fetches. The two std::execution tests also need
# NVIDIA stdexec, like Chapters 12, 13, and 15.
file(GLOB SOURCES CONFIGURE_DEPENDS "*.cpp")

set(STDEXEC_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/16x16-executor_scheduler_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/16x20-sender_channels_test.cpp
)
set(GMOCK_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/16x17-mock_executor_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/16x18-nice_vs_strict_test.cpp
)

include(GoogleTest)

foreach(SOURCE ${SOURCES})
    get_filename_component(EXEC_NAME ${SOURCE} NAME_WE)
    set(LIBS Threads::Threads)
    if(SOURCE IN_LIST STDEXEC_SOURCES)
        if(NOT STDEXEC_FOUND)
            message(STATUS "Chapter16: stdexec not available — skipping ${EXEC_NAME}")
            continue()
        endif()
        list(APPEND LIBS STDEXEC::stdexec)
    endif()
    set(IS_TEST FALSE)
    if(EXEC_NAME MATCHES "_test$")
        if(NOT GTEST_AVAILABLE)
            message(STATUS "Chapter16: GoogleTest not available — skipping ${EXEC_NAME}")
            continue()
        endif()
        if(SOURCE IN_LIST GMOCK_SOURCES)
            list(APPEND LIBS GTest::gmock)
        endif()
        list(APPEND LIBS GTest::gtest_main)
        set(IS_TEST TRUE)
    endif()

    add_executable(${EXEC_NAME} ${SOURCE})
    target_link_libraries(${EXEC_NAME} PRIVATE ${LIBS})
    target_compile_features(${EXEC_NAME} PRIVATE cxx_std_23)
    if(IS_TEST)
        # PRE_TEST lists the tests when ctest runs, not after every build.
        # DISABLED_ tests demonstrate failures and are skipped by default.
        gtest_discover_tests(${EXEC_NAME} DISCOVERY_MODE PRE_TEST)
    endif()
endforeach()

# Sanitizer builds that the chapter and the file headers name. Each one sits
# next to the example's plain build. ASan and TSan cannot share a binary, so a
# target is skipped when the whole build already enables the other sanitizer
# (ENABLE_ASAN or ENABLE_TSAN in the root CMakeLists.txt).
function(add_sanitized_example NAME SANITIZER SUFFIX)
    set(TARGET ${NAME}-${SUFFIX})
    add_executable(${TARGET} ${NAME}.cpp)
    target_compile_features(${TARGET} PRIVATE cxx_std_23)
    target_compile_options(${TARGET} PRIVATE -fsanitize=${SANITIZER} -fno-omit-frame-pointer -g ${ARGN})
    target_link_options(${TARGET} PRIVATE -fsanitize=${SANITIZER})
    target_link_libraries(${TARGET} PRIVATE Threads::Threads)
endfunction()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    if(NOT ENABLE_ASAN)
        # TSan needs some optimization to run at a usable speed (-O1, as in the chapter).
        add_sanitized_example(16x03-racy_aggregator thread tsan -O1)
        if(GTEST_AVAILABLE)
            add_sanitized_example(16x21-thread_pool_stress_test thread tsan -O1)
            target_link_libraries(16x21-thread_pool_stress_test-tsan PRIVATE GTest::gtest_main)
            gtest_discover_tests(16x21-thread_pool_stress_test-tsan
                DISCOVERY_MODE PRE_TEST TEST_PREFIX "tsan.")
        endif()
    endif()
    if(NOT ENABLE_TSAN)
        add_sanitized_example(16x05-dangling_reference address asan)
    endif()
    add_sanitized_example(16x06-signed_overflow undefined ubsan)
endif()
