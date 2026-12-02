// SPDX-License-Identifier: MIT
// The connection to the device: a COM port, or (for end-to-end tests) a named pipe with a fake
// device on the other end. Both are overlapped handles driven by boost::asio.
#pragma once

#include "serial/Settings.h"

#include <boost/asio/io_context.hpp>
#include <boost/asio/windows/stream_handle.hpp>

#include <functional>
#include <memory>
#include <string>

namespace winserial::serial
{

class Link
{
public:
    using Handler = std::function<void(const boost::system::error_code &, std::size_t)>;

    // Opens "COM5" (any case) with the given settings. Returns nullptr and sets *error to a message
    // for the user on failure (port missing, in use, settings refused by the driver).
    static std::unique_ptr<Link> OpenPort(boost::asio::io_context &io, const std::string &portName,
                                          const LineSettings &settings, std::string *error,
                                          const ControlLines &lines = {});
    // Connects to \\.\pipe\<name> (test transport, --test-pipe). Settings are not applied.
    static std::unique_ptr<Link> OpenPipe(boost::asio::io_context &io, const std::string &pipeName,
                                          std::string *error);

    void AsyncRead(boost::asio::mutable_buffer buffer, Handler handler);
    // Writes all bytes (several writes if needed), then calls the handler.
    void AsyncWrite(boost::asio::const_buffer buffer, Handler handler);
    void Close();

    // Line control. On the test pipe they change nothing and succeed (a pipe has no lines).
    // Returns false and sets *error when the driver refuses.
    bool SetDtr(bool on, std::string *error);
    bool SetRts(bool on, std::string *error);
    bool SetBreak(bool on, std::string *error); // break on: TX held low until it is turned off
    // New settings on the open port (Ctrl+] p); the port stays open.
    bool Reconfigure(const LineSettings &settings, const ControlLines &lines, std::string *error);
    bool IsPort() const { return isPort_; }

    // "COM5", or "pipe:<name>" for the test transport.
    const std::string &Name() const { return name_; }

private:
    Link(boost::asio::io_context &io, void *handle, std::string name, bool isPort);
    bool Escape(unsigned long function, const char *what, std::string *error);

    boost::asio::windows::stream_handle stream_;
    std::string name_;
    bool isPort_;
};

// "COM5" -> 5 (case-insensitive); 0 when the text is not COM<1-255>.
int PortNumber(const std::string &portName);

// "COM" followed by a digit (any case), valid or not ("COM0", "com12"): text that is meant as a
// port, so it is never taken as a profile id.
bool LooksLikePortName(const std::string &text);

// Message for a failed open of `portName` with Windows error `code`, e.g. "COM5 does not exist".
std::string DescribeOpenError(const std::string &portName, unsigned long code);

// Why a session ended on a read or write error, e.g. "the device was unplugged or the port was
// closed" for the errors Windows reports when a USB adapter is removed, instead of its own text
// ("The I/O operation has been aborted ...").
std::string DescribeLostError(const boost::system::error_code &ec);

// The settings Windows needs in a DCB; exposed for tests.
struct DcbFields
{
    unsigned long baud = 0;
    unsigned char byteSize = 8;
    unsigned char parity = 0;   // NOPARITY, ODDPARITY, EVENPARITY, MARKPARITY, SPACEPARITY
    unsigned char stopBits = 0; // ONESTOPBIT, ONE5STOPBITS, TWOSTOPBITS
    bool outxCtsFlow = false;
    bool rtsHandshake = false;  // RTS_CONTROL_HANDSHAKE, else RTS_CONTROL_ENABLE
    bool xonXoff = false;
    bool dtrEnable = true;      // DTR_CONTROL_ENABLE, else DTR_CONTROL_DISABLE
    bool rtsEnable = true;      // RTS_CONTROL_ENABLE, else RTS_CONTROL_DISABLE (without handshake)
};
DcbFields ToDcbFields(const LineSettings &settings, const ControlLines &lines = {});

} // namespace winserial::serial
