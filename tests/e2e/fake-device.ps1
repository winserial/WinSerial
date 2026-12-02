# SPDX-License-Identifier: MIT
# A pretend serial device on a named pipe, for end-to-end tests (WinSerial --test-pipe <name>).
# Behaves like a shell on a serial console: echoes what it receives (unless -NoEcho) and answers
# one line at a time, then prints "# " as a prompt.
#
#   hello      -> world
#   (other)    -> "unknown: <line> [<hex bytes>]"
#   eol        -> "eol: cr" / "eol: lf" / "eol: crlf": the line end it received
#   log        -> a line with keywords for highlighting (down, ok, an IP address)
#   mark       -> "marker: MARK_ONE fault" (for custom rules)
#   split      -> "port is down now", sent as "port is do" + 5 ms + "wn now"
#   colors     -> text in the device's own colors with a keyword inside
#   fullscreen -> a keyword inside the alternate screen (like vi or less), then one after it
#   echo off   -> stop echoing (echo on: start again)
#   bye        -> closes the pipe for good, like a device that was unplugged
#   reboot     -> closes the pipe, and opens it again 1.5 s later (unplugged and plugged back in)
#   Ctrl+C     -> prints ^C and a new prompt
#
#   pwsh -NoProfile -File tests\e2e\fake-device.ps1 -Pipe winserial-test [-NoEcho] [-Ready <file>]
param(
    [Parameter(Mandatory = $true)][string]$Pipe,
    [switch]$NoEcho,
    # Written once the pipe exists, so the test runner knows it can start WinSerial.
    [string]$Ready = ""
)
$ErrorActionPreference = "Stop"

function New-Server {
    [System.IO.Pipes.NamedPipeServerStream]::new($Pipe, [System.IO.Pipes.PipeDirection]::InOut, 1,
        [System.IO.Pipes.PipeTransmissionMode]::Byte, [System.IO.Pipes.PipeOptions]::None)
}
$server = New-Server
if ($Ready) { Set-Content -Path $Ready -Value "ready" }
$server.WaitForConnection()

$utf8 = [System.Text.UTF8Encoding]::new($false)
function Send([string]$text) {
    $bytes = $utf8.GetBytes($text)
    $server.Write($bytes, 0, $bytes.Length)
    $server.Flush()
}

$echo = -not $NoEcho
$line = [System.Collections.Generic.List[byte]]::new()

function Answer([string]$text, [string]$eol) {
    $hex = ($utf8.GetBytes($text) | ForEach-Object { $_.ToString("x2") }) -join " "
    # PowerShell compares strings with culture rules, which ignore control characters
    # ("`u{1}hello" -eq "hello"), so lines with them never match a command.
    if ($text -match '[\x00-\x1f]') { return "unknown: $text [$hex]`r`n" }
    switch ($text) {
        "" { return "" }
        "hello" { return "world`r`n" }
        "eol" { return "eol: $eol`r`n" }
        "log" { return "link down, status ok, ip 192.168.1.10`r`n" }
        "mark" { return "marker: MARK_ONE fault`r`n" }
        "split" {
            # A keyword split across two writes, 5 ms apart: still colored (held back, not lost).
            # Busy wait: Start-Sleep rounds up to the 15 ms system timer. The second part is sent
            # here, not returned, so PowerShell's own work does not add to the gap.
            Send "port is do"
            $sw = [System.Diagnostics.Stopwatch]::StartNew()
            while ($sw.Elapsed.TotalMilliseconds -lt 5) { }
            Send "wn now`r`n"
            return ""
        }
        "colors" { return "`e[1;34mblue text with error inside`e[0m plain`r`n" }
        "fullscreen" { return "`e[?1049hinside: error`r`n`e[?1049lback: error`r`n" }
        "echo off" { $script:echo = $false; return "echo off`r`n" }
        "echo on" { $script:echo = $true; return "echo on`r`n" }
        default { return "unknown: $text [$hex]`r`n" }
    }
}

Send "fake device ready`r`n# "
$buf = [byte[]]::new(4096)
try {
    for (;;) {
        $n = $server.Read($buf, 0, $buf.Length)
        if ($n -le 0) {
            # WinSerial closed the pipe (Ctrl+] r reopens it; when it exits, the test runner stops us).
            $server.Disconnect()
            $server.WaitForConnection()
            $line.Clear()
            Send "fake device ready`r`n# "
            continue
        }
        for ($i = 0; $i -lt $n; $i++) {
            $b = $buf[$i]
            if ($b -eq 0x03) {
                $line.Clear()
                Send "^C`r`n# "
            }
            elseif ($b -eq 0x0D -or $b -eq 0x0A) {
                $eol = "lf"
                if ($b -eq 0x0D) {
                    $eol = "cr"
                    if ($i + 1 -lt $n -and $buf[$i + 1] -eq 0x0A) { $eol = "crlf"; $i++ }
                }
                $text = $utf8.GetString($line.ToArray())
                $line.Clear()
                if ($echo) { Send "`r`n" }
                if ($text -eq "bye") {
                    Send "bye`r`n"
                    $server.Dispose()
                    exit 0
                }
                if ($text -eq "reboot") {
                    Send "rebooting`r`n"
                    $server.Dispose() # gone: opening the pipe fails until it is back
                    Start-Sleep -Milliseconds 1500
                    $server = New-Server
                    $server.WaitForConnection()
                    Send "fake device ready`r`n# "
                    break # the rest of this read was for the old connection
                }
                Send ((Answer $text $eol) + "# ")
            }
            elseif ($b -eq 0x7F -or $b -eq 0x08) {
                if ($line.Count -gt 0) {
                    $line.RemoveAt($line.Count - 1)
                    if ($echo) { Send "`b `b" }
                }
            }
            else {
                $line.Add($b)
                if ($echo) { $server.Write($buf, $i, 1); $server.Flush() }
            }
        }
    }
}
catch [System.IO.IOException] {
    # WinSerial went away while we were writing
}
finally {
    $server.Dispose()
}
