# Output to bin/Chapter14/
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/../bin/Chapter14)

# Every Chapter 14 example needs Boost.Asio (and the HTTP examples Boost.Beast),
# both header-only. The chapter itself builds against Boost 1.86, which added the
# deferred default completion token and cancel_after, and everything was tested
# with 1.92. The root CMakeLists.txt asks for 1.90, the floor of Chapter 15, and
# does the lookup; if Boost was not found, skip.
if(NOT BOOST_FOUND)
    message(STATUS "Chapter14: Boost >= 1.90 not available — skipping examples")
    return()
endif()

file(GLOB SOURCES "*.cpp")

foreach(SOURCE ${SOURCES})
    get_filename_component(EXEC_NAME ${SOURCE} NAME_WE)
    add_executable(${EXEC_NAME} ${SOURCE})
    target_link_libraries(${EXEC_NAME} PRIVATE Boost::headers Threads::Threads)
    target_compile_features(${EXEC_NAME} PRIVATE cxx_std_23)
endforeach()
