// SPDX-License-Identifier: MIT
#include "config/RegistrySettings.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using winserial::config::ReadSerialConfig;
using winserial::config::SerialConfig;
using winserial::config::WriteSerialConfig;

namespace
{
// A throwaway key per test run, deleted at the end.
struct TestKey
{
    std::wstring path = L"Software\\WinSerialTest\\" + std::to_wstring(::GetCurrentProcessId());
    ~TestKey() { ::RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str()); }
};
} // namespace

TEST_CASE("registry settings: defaults when the key does not exist")
{
    TestKey key;
    auto cfg = ReadSerialConfig(key.path.c_str());
    CHECK(cfg.Serial == 0);
    CHECK(cfg.BaudRate == 9600);
    CHECK(cfg.WordLength == 8);
    CHECK(cfg.StopBit == ONESTOPBIT);
    CHECK(cfg.Parity == NOPARITY);
    CHECK(cfg.FlowControl == 0);
    CHECK(cfg.KeywordHighlighting == 1);
    CHECK(cfg.EchoMode == 0);
}

TEST_CASE("registry settings: write then read back")
{
    TestKey key;
    SerialConfig in;
    in.Serial = 7;
    in.BaudRate = 115200;
    in.WordLength = 7;
    in.StopBit = 2;
    in.Parity = 2;
    in.FlowControl = 1;
    in.KeywordHighlighting = 0;
    in.EchoMode = 1;
    WriteSerialConfig(in, key.path.c_str());

    auto out = ReadSerialConfig(key.path.c_str());
    CHECK(out.Serial == 7);
    CHECK(out.BaudRate == 115200);
    CHECK(out.WordLength == 7);
    CHECK(out.StopBit == 2);
    CHECK(out.Parity == 2);
    CHECK(out.FlowControl == 1);
    CHECK(out.KeywordHighlighting == 0);
    CHECK(out.EchoMode == 1);
}
