# SPDX-License-Identifier: MIT
# Core library: everything except main(), so unit tests can link it.
add_library(winserial_core STATIC
    app/Help.cpp
    app/Help.h
    app/Session.cpp
    app/Session.h
    config/RegistrySettings.cpp
    config/RegistrySettings.h
    highlight/Colorize.cpp
    highlight/Colorize.h
    serial/Port.cpp
    serial/Port.h
    serial/PortList.cpp
    serial/PortList.h
    ui/Dialogs.cpp
    ui/Dialogs.h
)
target_include_directories(winserial_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${PROJECT_BINARY_DIR}/generated"
)
target_compile_definitions(winserial_core PUBLIC
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0A00   # Windows 10
)
target_compile_options(winserial_core PUBLIC /W4 /permissive- /utf-8)
target_link_libraries(winserial_core PUBLIC Boost::boost advapi32 user32 comctl32)

# Application
add_executable(WinSerial
    main.cpp
    resources/WinSerial.rc
    resources/WinSerial.manifest
    resources/resource.h
)
target_link_libraries(WinSerial PRIVATE winserial_core)
set_target_properties(WinSerial PROPERTIES OUTPUT_NAME "WinSerial")
