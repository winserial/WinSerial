// SPDX-License-Identifier: MIT
#include "serial/PortList.h"

#include <catch2/catch_test_macros.hpp>

using namespace winserial::serial;

TEST_CASE("port list: USB ids from the hardware id", "[ports]")
{
    CHECK(UsbIdFromHardwareId("USB\\VID_067B&PID_2303&REV_0300") == "067B:2303");
    CHECK(UsbIdFromHardwareId("FTDIBUS\\COMPORT&VID_0403&PID_6001") == "0403:6001");
    CHECK(UsbIdFromHardwareId("usb\\vid_10c4&pid_ea60") == "10C4:EA60");
    CHECK(UsbIdFromHardwareId("ACPI\\PNP0501").empty());
    CHECK(UsbIdFromHardwareId("USB\\VID_12").empty());
}

TEST_CASE("port list: serial number from the instance id", "[ports]")
{
    CHECK(SerialFromInstanceId("USB\\VID_0403&PID_6001\\A12345") == "A12345");
    CHECK(SerialFromInstanceId("USB\\VID_067B&PID_2303\\5&2C3F1B&0&3").empty());
    CHECK(SerialFromInstanceId("ACPI").empty());
    CHECK(SerialFromInstanceId("FTDIBUS\\VID_0403+PID_6015+FT12AB34A\\0000") == "FT12AB34");
    CHECK(SerialFromInstanceId("FTDIBUS\\VID_0403+PID_6015+\\0000").empty());
    CHECK(InterfaceFromInstanceId("FTDIBUS\\VID_0403+PID_6010+FT55AA11B\\0000") == "B");
    CHECK(InterfaceFromInstanceId("FTDIBUS\\VID_0403+PID_6015+FT12AB34A\\0000") == "A");
    CHECK(InterfaceFromInstanceId("USB\\VID_0403&PID_6001\\A12345").empty());
    CHECK(InterfaceFromInstanceId("FTDIBUS\\VID_0403+PID_6015+\\0000").empty());
}

TEST_CASE("port list: names", "[ports]")
{
    CHECK(StripPortSuffix("Prolific USB-to-Serial Comm Port (COM6)", "COM6") == "Prolific USB-to-Serial Comm Port");
    CHECK(StripPortSuffix("Communications Port", "COM1") == "Communications Port");

    PortInfo p;
    p.name = "COM6";
    p.number = 6;
    p.description = "Prolific USB-to-Serial Comm Port";
    CHECK(DisplayName(p) == "Prolific USB-to-Serial Comm Port (COM6)");
    CHECK(FormatPortLine(p) == "COM6    Prolific USB-to-Serial Comm Port");
    p.usbId = "067B:2303";
    p.serial = "A1";
    CHECK(FormatPortLine(p) == "COM6    Prolific USB-to-Serial Comm Port   USB 067B:2303 serial A1");
    p.description.clear();
    CHECK(DisplayName(p) == "COM6");
}

TEST_CASE("port list: reading the system list works", "[ports]")
{
    const auto ports = ListPorts();
    for (size_t i = 0; i < ports.size(); ++i)
    {
        CHECK(ports[i].number > 0);
        CHECK(ports[i].name == "COM" + std::to_string(ports[i].number));
        if (i > 0)
            CHECK(ports[i - 1].number < ports[i].number);
    }
}
