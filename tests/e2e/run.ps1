# SPDX-License-Identifier: MIT
# Runs one end-to-end script: starts the fake device (fake-device.ps1) on a new named pipe, then
# WinSerial inside a pseudo console driven by tools\conpty-run, which types and checks the output.
#
#   .\tests\e2e\run.ps1 -Script tests\e2e\basic-session.txt
#   .\tests\e2e\run.ps1 -Script tests\e2e\device\basic-shell.txt -Port COM3   # a real device
#
# Lines at the top of a script set up the run (conpty-run treats them as comments):
#   #! args: --test-pipe ${PIPE} --echo     WinSerial's arguments (${PIPE} = the pipe name)
#   #! device: -NoEcho                      fake-device.ps1 options
#   #! no-device                            do not start the fake device
# CTest runs every script in tests\e2e (tests\CMakeLists.txt).
param(
    [Parameter(Mandatory = $true)][string]$Script,
    [string]$Config = "Release",
    # Build folder with <Config>\WinSerial.exe and <Config>\conpty-run.exe (default: <repo>\build)
    [string]$BuildDir = "",
    [int]$Timeout = 20,
    # Real device instead of the fake one (scripts in tests\e2e\device): WinSerial opens this port,
    # e.g. -Port COM3 or -Port COM3:115200; the script's own "#! args" are added after it.
    [string]$Port = ""
)
$ErrorActionPreference = "Stop"

$root = Resolve-Path "$PSScriptRoot\..\.."
if (-not $BuildDir) { $BuildDir = Join-Path $root "build" }
$exe = Join-Path $BuildDir "$Config\WinSerial.exe"
$driver = Join-Path $BuildDir "$Config\conpty-run.exe"
foreach ($f in @($exe, $driver)) {
    if (-not (Test-Path $f)) { throw "Missing $f - build first (cmake --build --preset release)" }
}

$name = [System.IO.Path]::GetFileNameWithoutExtension($Script)
$pipe = "winserial-e2e-$name-$PID"
$work = Join-Path $BuildDir "e2e"
New-Item -ItemType Directory -Force $work | Out-Null
$log = Join-Path $work "$name.log"
$ready = Join-Path $work "$name.ready"
Remove-Item -Force $ready -ErrorAction SilentlyContinue

$lines = Get-Content -Path (Resolve-Path $Script)
$exeArgs = @()
$deviceArgs = @()
$useDevice = $true
foreach ($l in $lines) {
    if ($l -match '^#!\s*args:\s*(.*)$') { $exeArgs = @($Matches[1].Replace('${PIPE}', $pipe) -split '\s+' | Where-Object { $_ }) }
    elseif ($l -match '^#!\s*device:\s*(.*)$') { $deviceArgs = @($Matches[1] -split '\s+' | Where-Object { $_ }) }
    elseif ($l -match '^#!\s*no-device') { $useDevice = $false }
}
if ($Port) {
    $useDevice = $false
    $exeArgs = @($Port) + $exeArgs
}

$device = $null
try {
    if ($useDevice) {
        $deviceScript = Join-Path $PSScriptRoot "fake-device.ps1"
        $device = Start-Process -FilePath "pwsh" -PassThru -NoNewWindow `
            -ArgumentList (@("-NoProfile", "-File", $deviceScript, "-Pipe", $pipe, "-Ready", $ready) + $deviceArgs)
        $deadline = (Get-Date).AddSeconds(15)
        while (-not (Test-Path $ready)) {
            if ($device.HasExited) { throw "fake device exited early ($($device.ExitCode))" }
            if ((Get-Date) -gt $deadline) { throw "fake device did not start" }
            Start-Sleep -Milliseconds 50
        }
    }
    Push-Location $root
    try {
        & $driver --timeout $Timeout --log $log --script (Resolve-Path $Script) -- $exe @exeArgs
        $code = $LASTEXITCODE
    }
    finally {
        Pop-Location
    }
}
finally {
    if ($device -and -not $device.HasExited) { Stop-Process -Id $device.Id -Force -ErrorAction SilentlyContinue }
}
Write-Host "Raw output saved to $log"
exit $code
