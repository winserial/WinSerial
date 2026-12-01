// SPDX-License-Identifier: Apache-2.0
// Derived from SerialPortForWindowsTerminal by Zhou-zhi-peng
// (https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal), with changes by wjdready.
// Modified by winserial: moved out of WinSerial.cpp; entry formatting split out for tests.
#include "serial/PortList.h"

#include <windows.h>

#include <cwchar>

namespace winserial::serial
{

PortEntry MakePortEntry(const std::wstring &valueName, const std::wstring &portName)
{
    std::wstring name = valueName;
    auto idx = name.find_last_of(L'\\');
    if (idx != name.npos)
        name = name.substr(idx + 1);
    name += L" (";
    name += portName;
    name += L")";
    // Port names are "COMn"; the number follows the 3-letter prefix.
    int number = portName.size() > 3 ? static_cast<int>(std::wcstoul(portName.c_str() + 3, nullptr, 10)) : 0;
    return {name, number};
}

std::vector<PortEntry> GetAllPorts()
{
    std::vector<PortEntry> ports;
    HKEY hRegKey;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Hardware\\DeviceMap\\SerialComm", 0, KEY_READ, &hRegKey) == ERROR_SUCCESS)
    {
        for (DWORD index = 0;; ++index)
        {
            wchar_t szName[MAX_PATH] = {0};
            wchar_t szPort[MAX_PATH] = {0};
            DWORD nValueSize = MAX_PATH - 1;
            DWORD nDataSize = (MAX_PATH - 1) * sizeof(wchar_t);
            DWORD nType;
            if (::RegEnumValueW(hRegKey, index, szName, &nValueSize, nullptr, &nType,
                                reinterpret_cast<BYTE *>(szPort), &nDataSize) == ERROR_NO_MORE_ITEMS)
                break;
            ports.push_back(MakePortEntry(szName, szPort));
        }
        ::RegCloseKey(hRegKey);
    }
    return ports;
}

} // namespace winserial::serial
