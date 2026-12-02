# SPDX-License-Identifier: MIT
find_package(Catch2 3 CONFIG REQUIRED)

add_executable(winserial_tests
    test_command_line.cpp
    test_config.cpp
    test_console.cpp
    test_escape_keys.cpp
    test_help.cpp
    test_highlight.cpp
    test_line_control.cpp
    test_line_mode.cpp
    test_log.cpp
    test_picker.cpp
    test_port_list.cpp
    test_profiles.cpp
    test_reconnect.cpp
    test_rules.cpp
    test_settings.cpp
    test_utf8.cpp
    test_wt.cpp
)
target_link_libraries(winserial_tests PRIVATE winserial_core Catch2::Catch2WithMain)

# Catch2's test discovery (CatchAddTests.cmake) passes the JSON test list to CMake unquoted, so a
# ';' in a test name splits it and the build fails with "JSON failed parsing". Catch it here with a
# clear message instead.
file(GLOB _winserial_test_sources "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
foreach(_src IN LISTS _winserial_test_sources)
    file(STRINGS "${_src}" _bad REGEX "TEST_CASE\\(\"[^\"]*[;]")
    if(_bad)
        message(FATAL_ERROR "${_src}: a TEST_CASE name contains ';', which breaks Catch2 test discovery:\n${_bad}")
    endif()
endforeach()

include(Catch)
catch_discover_tests(winserial_tests)

# PowerShell checks: release tag rules, every script parses, every source file has a license line.
find_program(WINSERIAL_PWSH NAMES pwsh)
if(WINSERIAL_PWSH)
    add_test(NAME tag-version-rules
             COMMAND "${WINSERIAL_PWSH}" -NoProfile -File "${CMAKE_CURRENT_SOURCE_DIR}/scripts/TagVersion.Tests.ps1")
    add_test(NAME powershell-scripts-parse
             COMMAND "${WINSERIAL_PWSH}" -NoProfile -File "${CMAKE_CURRENT_SOURCE_DIR}/scripts/Parse-Scripts.Tests.ps1")
    add_test(NAME spdx-license-lines
             COMMAND "${WINSERIAL_PWSH}" -NoProfile -File "${CMAKE_CURRENT_SOURCE_DIR}/scripts/Spdx.Tests.ps1")

    # End-to-end: WinSerial in a pseudo console against the fake device (tests/e2e/run.ps1).
    file(GLOB _winserial_e2e_scripts "${CMAKE_CURRENT_SOURCE_DIR}/e2e/*.txt")
    foreach(_script IN LISTS _winserial_e2e_scripts)
        get_filename_component(_name "${_script}" NAME_WE)
        add_test(NAME e2e-${_name}
                 COMMAND "${WINSERIAL_PWSH}" -NoProfile -File "${CMAKE_CURRENT_SOURCE_DIR}/e2e/run.ps1"
                         -Script "${_script}" -BuildDir "${PROJECT_BINARY_DIR}" -Config $<CONFIG>)
    endforeach()
else()
    message(STATUS "pwsh not found: PowerShell tests skipped")
endif()
