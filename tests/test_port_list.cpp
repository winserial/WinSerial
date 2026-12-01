// SPDX-License-Identifier: MIT
#include "serial/PortList.h"

#include <catch2/catch_test_macros.hpp>

using winserial::serial::MakePortEntry;

TEST_CASE("port list: SERIALCOMM value to display name and number")
{
    auto e = MakePortEntry(L"\\Device\\Silabser0", L"COM5");
    CHECK(e.first == L"Silabser0 (COM5)");
    CHECK(e.second == 5);

    e = MakePortEntry(L"\\Device\\VCP12", L"COM12");
    CHECK(e.first == L"VCP12 (COM12)");
    CHECK(e.second == 12);

    e = MakePortEntry(L"Serial0", L"COM1");
    CHECK(e.first == L"Serial0 (COM1)");
    CHECK(e.second == 1);
}

TEST_CASE("port list: reading the Registry does not fail without ports")
{
    auto ports = winserial::serial::GetAllPorts();
    for (const auto &p : ports)
        CHECK(p.second > 0);
}
