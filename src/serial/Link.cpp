// SPDX-License-Identifier: MIT
#include "serial/Link.h"

#include "util/Utf8.h"

#include <windows.h>

#include <boost/asio/error.hpp>
#include <boost/asio/write.hpp>

#include <cctype>
#include <system_error>

namespace winserial::serial
{
namespace
{

// Windows' text for an error code, in UTF-8. std::system_category().message() returns it in the
// ANSI code page, which is UTF-8 only through the manifest on Windows 10 1903 and later; the
// installer also allows 1809 (LTSC 2019), where a localized message would come out garbled.
std::string SystemMessage(unsigned long code)
{
    wchar_t *buffer = nullptr;
    const DWORD n = ::FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                         FORMAT_MESSAGE_IGNORE_INSERTS,
                                     nullptr, code, 0, reinterpret_cast<wchar_t *>(&buffer), 0, nullptr);
    std::wstring text = n && buffer ? std::wstring(buffer, n) : std::wstring();
    if (buffer)
        ::LocalFree(buffer);
    while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n' || text.back() == L' ' || text.back() == L'.'))
        text.pop_back();
    return text.empty() ? "error " + std::to_string(code) : util::WideToUtf8(text);
}

// Applies the settings to an open COM handle. Returns false and sets *error on failure.
bool ApplySettings(HANDLE h, const std::string &portName, const LineSettings &settings, const ControlLines &lines,
                   std::string *error)
{
    DCB dcb{};
    dcb.DCBlength = sizeof(dcb);
    if (!::GetCommState(h, &dcb))
    {
        *error = portName + ": cannot read the port settings: " + SystemMessage(::GetLastError());
        return false;
    }
    const DcbFields f = ToDcbFields(settings, lines);
    dcb.BaudRate = f.baud;
    dcb.ByteSize = f.byteSize;
    dcb.Parity = f.parity;
    dcb.StopBits = f.stopBits;
    dcb.fBinary = TRUE;
    dcb.fParity = f.parity != NOPARITY;
    dcb.fOutxCtsFlow = f.outxCtsFlow;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = f.dtrEnable ? DTR_CONTROL_ENABLE : DTR_CONTROL_DISABLE;
    dcb.fDsrSensitivity = FALSE;
    dcb.fTXContinueOnXoff = TRUE;
    dcb.fOutX = f.xonXoff;
    dcb.fInX = f.xonXoff;
    dcb.fErrorChar = FALSE;
    dcb.fNull = FALSE;
    dcb.fRtsControl = f.rtsHandshake ? RTS_CONTROL_HANDSHAKE : f.rtsEnable ? RTS_CONTROL_ENABLE : RTS_CONTROL_DISABLE;
    dcb.fAbortOnError = FALSE;
    if (!::SetCommState(h, &dcb))
    {
        *error = portName + ": the driver does not accept " + Describe(settings) + ": " +
                 SystemMessage(::GetLastError());
        return false;
    }

    // A read completes as soon as some bytes have arrived and the line is quiet for 1 ms
    // (same as boost::asio::serial_port).
    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = 1;
    if (!::SetCommTimeouts(h, &timeouts))
    {
        *error = portName + ": cannot set timeouts: " + SystemMessage(::GetLastError());
        return false;
    }
    return true;
}

} // namespace

int PortNumber(const std::string &portName)
{
    if (portName.size() < 4 || portName.size() > 6)
        return 0;
    for (int i = 0; i < 3; ++i)
    {
        if (std::toupper(static_cast<unsigned char>(portName[i])) != "COM"[i])
            return 0;
    }
    int n = 0;
    for (size_t i = 3; i < portName.size(); ++i)
    {
        if (!std::isdigit(static_cast<unsigned char>(portName[i])))
            return 0;
        n = n * 10 + (portName[i] - '0');
    }
    return (portName[3] != '0' && n >= 1 && n <= 255) ? n : 0;
}

bool LooksLikePortName(const std::string &text)
{
    return text.size() >= 4 && std::toupper(static_cast<unsigned char>(text[0])) == 'C' &&
           std::toupper(static_cast<unsigned char>(text[1])) == 'O' &&
           std::toupper(static_cast<unsigned char>(text[2])) == 'M' &&
           std::isdigit(static_cast<unsigned char>(text[3]));
}

std::string DescribeOpenError(const std::string &portName, unsigned long code)
{
    switch (code)
    {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
        return portName + " does not exist (winserial --list-ports shows the ports)";
    case ERROR_ACCESS_DENIED:
    case ERROR_SHARING_VIOLATION:
        return portName + " is in use by another program";
    default:
        return "cannot open " + portName + ": " + SystemMessage(code);
    }
}

std::string DescribeLostError(const boost::system::error_code &ec)
{
    if (ec == boost::asio::error::eof)
        return "the other end closed it";
    if (ec.category() == boost::system::system_category())
    {
        switch (ec.value())
        {
        case ERROR_OPERATION_ABORTED:    // USB serial drivers fail pending I/O this way on removal
        case ERROR_ACCESS_DENIED:
        case ERROR_BAD_COMMAND:
        case ERROR_GEN_FAILURE:
        case ERROR_DEVICE_NOT_CONNECTED:
        case ERROR_DEVICE_REMOVED:
        case ERROR_FILE_NOT_FOUND:
            return "the device was unplugged or the port was closed";
        case ERROR_BROKEN_PIPE:
        case ERROR_PIPE_NOT_CONNECTED:
            return "the other end closed it";
        default:
            break;
        }
    }
    if (ec.category() == boost::system::system_category())
        return SystemMessage(static_cast<unsigned long>(ec.value()));
    return ec.message();
}

DcbFields ToDcbFields(const LineSettings &settings, const ControlLines &lines)
{
    DcbFields f;
    f.baud = settings.baud;
    f.byteSize = static_cast<unsigned char>(settings.dataBits);
    switch (settings.parity)
    {
    case Parity::Odd: f.parity = ODDPARITY; break;
    case Parity::Even: f.parity = EVENPARITY; break;
    case Parity::Mark: f.parity = MARKPARITY; break;
    case Parity::Space: f.parity = SPACEPARITY; break;
    default: f.parity = NOPARITY; break;
    }
    switch (settings.stopBits)
    {
    case StopBits::OnePointFive: f.stopBits = ONE5STOPBITS; break;
    case StopBits::Two: f.stopBits = TWOSTOPBITS; break;
    default: f.stopBits = ONESTOPBIT; break;
    }
    f.outxCtsFlow = settings.flow == FlowControl::RtsCts;
    f.rtsHandshake = settings.flow == FlowControl::RtsCts;
    f.xonXoff = settings.flow == FlowControl::XonXoff;
    f.dtrEnable = lines.dtr;
    f.rtsEnable = lines.rts;
    return f;
}

Link::Link(boost::asio::io_context &io, void *handle, std::string name, bool isPort)
    : stream_(io, static_cast<HANDLE>(handle)), name_(std::move(name)), isPort_(isPort)
{
}

bool Link::Escape(unsigned long function, const char *what, std::string *error)
{
    if (!isPort_)
        return true;
    if (::EscapeCommFunction(stream_.native_handle(), function))
        return true;
    *error = name_ + ": cannot " + what + ": " + SystemMessage(::GetLastError());
    return false;
}

bool Link::SetDtr(bool on, std::string *error)
{
    return Escape(on ? SETDTR : CLRDTR, on ? "set DTR" : "clear DTR", error);
}

bool Link::SetRts(bool on, std::string *error)
{
    return Escape(on ? SETRTS : CLRRTS, on ? "set RTS" : "clear RTS", error);
}

bool Link::SetBreak(bool on, std::string *error)
{
    return Escape(on ? SETBREAK : CLRBREAK, on ? "send a break" : "end the break", error);
}

bool Link::Reconfigure(const LineSettings &settings, const ControlLines &lines, std::string *error)
{
    if (auto problem = CheckSettings(settings))
    {
        *error = name_ + ": " + *problem;
        return false;
    }
    return !isPort_ || ApplySettings(stream_.native_handle(), name_, settings, lines, error);
}

std::unique_ptr<Link> Link::OpenPort(boost::asio::io_context &io, const std::string &portName,
                                     const LineSettings &settings, std::string *error, const ControlLines &lines)
{
    const int number = PortNumber(portName);
    if (number == 0)
    {
        *error = "'" + portName + "' is not a port name (COM1 to COM255)";
        return nullptr;
    }
    if (auto problem = CheckSettings(settings))
    {
        *error = portName + ": " + *problem;
        return nullptr;
    }
    const std::string name = "COM" + std::to_string(number);
    const std::wstring path = L"\\\\.\\" + util::Utf8ToWide(name);
    HANDLE h = ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                             FILE_FLAG_OVERLAPPED, nullptr);
    if (h == INVALID_HANDLE_VALUE)
    {
        *error = DescribeOpenError(name, ::GetLastError());
        return nullptr;
    }
    if (!ApplySettings(h, name, settings, lines, error))
    {
        ::CloseHandle(h);
        return nullptr;
    }
    return std::unique_ptr<Link>(new Link(io, h, name, true));
}

std::unique_ptr<Link> Link::OpenPipe(boost::asio::io_context &io, const std::string &pipeName, std::string *error)
{
    const std::wstring path = L"\\\\.\\pipe\\" + util::Utf8ToWide(pipeName);
    HANDLE h = ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                             FILE_FLAG_OVERLAPPED, nullptr);
    if (h == INVALID_HANDLE_VALUE)
    {
        *error = "cannot open test pipe " + pipeName + ": " + SystemMessage(::GetLastError());
        return nullptr;
    }
    return std::unique_ptr<Link>(new Link(io, h, "pipe:" + pipeName, false));
}

void Link::AsyncRead(boost::asio::mutable_buffer buffer, Handler handler)
{
    stream_.async_read_some(buffer, std::move(handler));
}

void Link::AsyncWrite(boost::asio::const_buffer buffer, Handler handler)
{
    boost::asio::async_write(stream_, buffer, std::move(handler));
}

void Link::Close()
{
    boost::system::error_code ignored;
    stream_.close(ignored);
}

} // namespace winserial::serial
