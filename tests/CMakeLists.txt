# Device tests for the June-16th model. Built when ASP_BUILD_TESTS is ON; they reuse the framework's
# test helpers (framework/tests/common and framework/tests/signals).
# Catch2 prints std::string_view only when it is itself built as C++17 or newer.
set(CMAKE_CXX_STANDARD 20)
asp_find_catch2()

set(ASP_FRAMEWORK_TESTS_DIR "${ANALOG_FRAMEWORK_DIR}/tests")

# The allocation counter replaces global operator new, so its objects go into each test program.
add_library(asp_device_test_harness OBJECT
    "${ASP_FRAMEWORK_TESTS_DIR}/common/DeviceHarness.cpp"
    "${ASP_FRAMEWORK_TESTS_DIR}/common/AllocationCounter.cpp")
target_include_directories(asp_device_test_harness PUBLIC "${ASP_FRAMEWORK_TESTS_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(asp_device_test_harness PUBLIC analog::core Catch2::Catch2)

function(asp_add_device_test name source)
    add_executable(${name} devices/june-16th/${source})
    target_link_libraries(${name} PRIVATE asp_device_test_harness Catch2::Catch2WithMain)
    if(MSVC)
        target_compile_options(${name} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME ${name} COMMAND ${name})
endfunction()

asp_add_device_test(june_16th_api june_api_test.cpp)
asp_add_device_test(june_16th_robustness june_robustness_test.cpp)
asp_add_device_test(june_16th_stereo june_stereo_test.cpp)
