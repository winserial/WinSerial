// SPDX-License-Identifier: MIT
#include "serial/PortList.h"

#include "serial/Link.h"
#include "util/Utf8.h"

#include <windows.h>

#include <devguid.h>
#include <setupapi.h>

#include <algorithm>
#include <cctype>

namespace winserial::serial
{
namespace
{

std::string Upper(std::string s)
{
    for (auto &c : s)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string RegistryString(HKEY key, const wchar_t *name)
{
    wchar_t buf[256] = {};
    DWORD size = sizeof(buf) - sizeof(wchar_t);
    DWORD type = 0;
    if (::RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE *>(buf), &size) != ERROR_SUCCESS ||
        type != REG_SZ)
        return {};
    return util::WideToUtf8(buf);
}

std::string DeviceProperty(HDEVINFO devs, SP_DEVINFO_DATA &dev, DWORD property)
{
    wchar_t buf[512] = {};
    // REG_MULTI_SZ properties (hardware ids) give the first string, which is the most specific.
    if (!::SetupDiGetDeviceRegistryPropertyW(devs, &dev, property, nullptr, reinterpret_cast<BYTE *>(buf),
                                             sizeof(buf) - 2 * sizeof(wchar_t), nullptr))
        return {};
    return util::WideToUtf8(buf);
}

void AddFromSetupApi(std::vector<PortInfo> &ports)
{
    HDEVINFO devs = ::SetupDiGetClassDevsW(&GUID_DEVCLASS_PORTS, nullptr, nullptr, DIGCF_PRESENT);
    if (devs == INVALID_HANDLE_VALUE)
        return;
    SP_DEVINFO_DATA dev{};
    dev.cbSize = sizeof(dev);
    for (DWORD i = 0; ::SetupDiEnumDeviceInfo(devs, i, &dev); ++i)
    {
        HKEY key = ::SetupDiOpenDevRegKey(devs, &dev, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
        if (key == INVALID_HANDLE_VALUE)
            continue;
        const std::string portName = RegistryString(key, L"PortName");
        ::RegCloseKey(key);
        const int number = PortNumber(portName);
        if (number == 0)
            continue; // LPT ports are in the same class

        PortInfo p;
        p.number = number;
        p.name = "COM" + std::to_string(number);
        p.description = StripPortSuffix(DeviceProperty(devs, dev, SPDRP_FRIENDLYNAME), p.name);
        if (p.description.empty())
            p.description = DeviceProperty(devs, dev, SPDRP_DEVICEDESC);
        p.usbId = UsbIdFromHardwareId(DeviceProperty(devs, dev, SPDRP_HARDWAREID));
        if (!p.usbId.empty())
        {
            wchar_t id[512] = {};
            if (::SetupDiGetDeviceInstanceIdW(devs, &dev, id, static_cast<DWORD>(std::size(id)), nullptr))
            {
                p.serial = SerialFromInstanceId(util::WideToUtf8(id));
                p.usbInterface = InterfaceFromInstanceId(util::WideToUtf8(id));
            }
        }
        ports.push_back(std::move(p));
    }
    ::SetupDiDestroyDeviceInfoList(devs);
}

void AddFromSerialComm(std::vector<PortInfo> &ports)
{
    HKEY key;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\SERIALCOMM", 0, KEY_READ, &key) != ERROR_SUCCESS)
        return;
    for (DWORD i = 0;; ++i)
    {
        wchar_t valueName[256] = {};
        wchar_t data[64] = {};
        DWORD nameLen = static_cast<DWORD>(std::size(valueName));
        DWORD dataSize = sizeof(data) - sizeof(wchar_t);
        DWORD type = 0;
        const LONG rc = ::RegEnumValueW(key, i, valueName, &nameLen, nullptr, &type, reinterpret_cast<BYTE *>(data),
                                        &dataSize);
        if (rc == ERROR_NO_MORE_ITEMS)
            break;
        if (rc != ERROR_SUCCESS || type != REG_SZ)
            continue;
        const int number = PortNumber(util::WideToUtf8(data));
        if (number == 0 || std::any_of(ports.begin(), ports.end(), [&](const PortInfo &p) { return p.number == number; }))
            continue;
        // "\Device\BthModem0" -> "BthModem0"
        std::string device = util::WideToUtf8(valueName);
        if (auto slash = device.find_last_of('\\'); slash != std::string::npos)
            device = device.substr(slash + 1);
        PortInfo p;
        p.number = number;
        p.name = "COM" + std::to_string(number);
        p.description = device;
        ports.push_back(std::move(p));
    }
    ::RegCloseKey(key);
}

} // namespace

std::vector<PortInfo> ListPorts()
{
    std::vector<PortInfo> ports;
    AddFromSetupApi(ports);
    AddFromSerialComm(ports);
    std::sort(ports.begin(), ports.end(), [](const PortInfo &a, const PortInfo &b) { return a.number < b.number; });
    return ports;
}

std::string FormatPortLine(const PortInfo &port)
{
    std::string line = port.name;
    line.resize(std::max<size_t>(line.size() + 1, 8), ' ');
    line += port.description;
    if (!port.usbId.empty())
    {
        line += "   USB " + port.usbId;
        if (!port.serial.empty())
            line += " serial " + port.serial;
    }
    return line;
}

std::string DisplayName(const PortInfo &port)
{
    return port.description.empty() ? port.name : port.description + " (" + port.name + ")";
}

std::string UsbIdFromHardwareId(const std::string &hardwareId)
{
    const std::string up = Upper(hardwareId);
    const auto vid = up.find("VID_");
    const auto pid = up.find("PID_");
    if (vid == std::string::npos || pid == std::string::npos || vid + 8 > up.size() || pid + 8 > up.size())
        return {};
    const std::string v = up.substr(vid + 4, 4);
    const std::string p = up.substr(pid + 4, 4);
    auto isHex = [](const std::string &s) {
        return std::all_of(s.begin(), s.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)); });
    };
    if (!isHex(v) || !isHex(p))
        return {};
    return v + ":" + p;
}

std::string SerialFromInstanceId(const std::string &instanceId)
{
    // FTDI's driver: "FTDIBUS\VID_0403+PID_6015+FT12AB34A\0000", the serial number plus the
    // interface letter (A, B, ...).
    if (const auto plus = instanceId.find("+PID_"); plus != std::string::npos)
    {
        const auto start = instanceId.find('+', plus + 1);
        const auto end = instanceId.find('\\', plus);
        if (start == std::string::npos || end == std::string::npos || start + 2 >= end)
            return {};
        std::string serial = instanceId.substr(start + 1, end - start - 1);
        const char last = serial.back();
        if (last >= 'A' && last <= 'D')
            serial.pop_back();
        return serial;
    }
    const auto slash = instanceId.find_last_of('\\');
    if (slash == std::string::npos || slash + 1 >= instanceId.size())
        return {};
    const std::string last = instanceId.substr(slash + 1);
    return last.find('&') == std::string::npos ? last : std::string();
}

std::string InterfaceFromInstanceId(const std::string &instanceId)
{
    const auto plus = instanceId.find("+PID_");
    if (plus == std::string::npos)
        return {};
    const auto end = instanceId.find('\\', plus);
    if (end == std::string::npos || end == 0)
        return {};
    const char last = instanceId[end - 1];
    const std::string serial = SerialFromInstanceId(instanceId);
    return (last >= 'A' && last <= 'D' && !serial.empty()) ? std::string(1, last) : std::string();
}

std::string StripPortSuffix(const std::string &friendlyName, const std::string &portName)
{
    const std::string suffix = " (" + portName + ")";
    if (friendlyName.size() > suffix.size() &&
        friendlyName.compare(friendlyName.size() - suffix.size(), suffix.size(), suffix) == 0)
        return friendlyName.substr(0, friendlyName.size() - suffix.size());
    return friendlyName;
}

} // namespace winserial::serial
