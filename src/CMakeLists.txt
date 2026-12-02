# SPDX-License-Identifier: MIT
# Core library: everything except main(), so unit tests can link it.
add_library(winserial_core STATIC
    app/Bridge.cpp
    app/Bridge.h
    app/EscapeKeys.cpp
    app/EscapeKeys.h
    app/Help.cpp
    app/Help.h
    app/OpenPlan.cpp
    app/OpenPlan.h
    app/PickerFlow.cpp
    app/PickerFlow.h
    app/ProfileCommands.cpp
    app/ProfileCommands.h
    app/Reconnect.cpp
    app/Reconnect.h
    app/RulesCommands.cpp
    app/RulesCommands.h
    app/RulesSource.cpp
    app/RulesSource.h
    app/Session.cpp
    app/Session.h
    cli/CommandLine.cpp
    cli/CommandLine.h
    config/HighlightConfig.cpp
    config/HighlightConfig.h
    config/JsonFile.cpp
    config/JsonFile.h
    config/Migration.cpp
    config/Migration.h
    config/Profiles.cpp
    config/Profiles.h
    console/Console.cpp
    console/Console.h
    console/InputReader.cpp
    console/InputReader.h
    console/OutputWriter.cpp
    console/OutputWriter.h
    highlight/Highlighter.cpp
    highlight/Highlighter.h
    highlight/Rules.cpp
    highlight/Rules.h
    highlight/VtScanner.cpp
    highlight/VtScanner.h
    log/LogText.cpp
    log/LogText.h
    log/SessionLog.cpp
    log/SessionLog.h
    picker/DialogUtil.cpp
    picker/DialogUtil.h
    picker/PickerLoop.cpp
    picker/PickerLoop.h
    picker/PickerModel.cpp
    picker/PickerModel.h
    picker/PickerView.cpp
    picker/PickerView.h
    picker/PortSettingsDialog.cpp
    picker/PortSettingsDialog.h
    picker/ProfileDialog.cpp
    picker/ProfileDialog.h
    picker/ProfileForm.cpp
    picker/ProfileForm.h
    serial/LineMode.cpp
    serial/LineMode.h
    serial/Link.cpp
    serial/Link.h
    serial/PortList.cpp
    serial/PortList.h
    serial/Settings.cpp
    serial/Settings.h
    util/Paths.cpp
    util/Paths.h
    util/Utf8.cpp
    util/Utf8.h
    wt/Fragment.cpp
    wt/Fragment.h
    wt/Jsonc.cpp
    wt/Jsonc.h
    wt/LegacyProfile.cpp
    wt/LegacyProfile.h
    wt/TerminalSettings.cpp
    wt/TerminalSettings.h
)
target_include_directories(winserial_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${PROJECT_BINARY_DIR}/generated"
)
target_compile_definitions(winserial_core PUBLIC
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0A00   # Windows 10
    # Windows error texts from Boost.System in UTF-8, not the ANSI code page: that is UTF-8 only
    # through the manifest on Windows 10 1903 and later, and the installer allows 1809.
    BOOST_SYSTEM_USE_UTF8
)
target_compile_options(winserial_core PUBLIC /W4 /permissive- /utf-8)
target_link_libraries(winserial_core PUBLIC Boost::boost PCRE2::8BIT nlohmann_json::nlohmann_json
    advapi32 user32 comctl32 setupapi)
target_compile_definitions(winserial_core PRIVATE PCRE2_STATIC)

# Application
add_executable(WinSerial
    main.cpp
    resources/WinSerial.rc
    resources/WinSerial.manifest
    resources/resource.h
)
target_link_libraries(WinSerial PRIVATE winserial_core)
set_target_properties(WinSerial PROPERTIES OUTPUT_NAME "WinSerial")
