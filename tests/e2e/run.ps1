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
#   #! config: tests\e2e\rules\custom.json  copied as highlight.json into the test's settings folder
#   #! before: --save e2e COM9 --echo       run WinSerial with these arguments first (must succeed);
#                                           may be repeated
#   #! wt-settings: tests\e2e\wt\x.json     copied as the test's Windows Terminal settings.json
#   #! wt-state: tests\e2e\wt\x.json        copied as the test's Windows Terminal state.json
#   #! wt-fragment: tests\e2e\wt\x.json     copied as the test's installed WinSerial fragment
# Windows Terminal files go to build\e2e\<name>-wt (WINSERIAL_WT_FRAGMENTS_DIR = ${WT}\Fragments,
# WINSERIAL_WT_SETTINGS = ${WT}\settings.json), so tests never change the real Windows Terminal.
# WinSerial uses its own settings folder per script (WINSERIAL_CONFIG_DIR = build\e2e\<name>-config,
# emptied first), so your own highlight.json never affects a test; scripts can use ${CONFIG}.
# Session logs go to ${CONFIG}\logs (WINSERIAL_LOG_DIR).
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

$configDir = Join-Path $work "$name-config"
Remove-Item -Recurse -Force $configDir -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $configDir | Out-Null

# Windows Terminal files of this script (never the real ones): ${WT}\Fragments, ${WT}\settings.json.
$wtDir = Join-Path $work "$name-wt"
Remove-Item -Recurse -Force $wtDir -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $wtDir | Out-Null
$oldWtFragments = $env:WINSERIAL_WT_FRAGMENTS_DIR
$oldWtSettings = $env:WINSERIAL_WT_SETTINGS
$env:WINSERIAL_WT_FRAGMENTS_DIR = Join-Path $wtDir "Fragments"
$env:WINSERIAL_WT_SETTINGS = Join-Path $wtDir "settings.json"
$oldLogDir = $env:WINSERIAL_LOG_DIR
$env:WINSERIAL_LOG_DIR = Join-Path $configDir "logs"

$scriptText = (Get-Content -Raw -Path (Resolve-Path $Script)).Replace('${CONFIG}', $configDir).Replace('${WT}', $wtDir)
$scriptPath = Join-Path $work "$name.script.txt"
Set-Content -Path $scriptPath -Value $scriptText -Encoding utf8NoBOM -NoNewline

$exeArgs = @()
$deviceArgs = @()
$before = @()
$useDevice = $true
foreach ($l in ($scriptText -split "`r?`n")) {
    if ($l -match '^#!\s*before:\s*(.*)$') { $before += , @($Matches[1] -split '\s+' | Where-Object { $_ }) }
    if ($l -match '^#!\s*args:\s*(.*)$') { $exeArgs = @($Matches[1].Replace('${PIPE}', $pipe) -split '\s+' | Where-Object { $_ }) }
    elseif ($l -match '^#!\s*device:\s*(.*)$') { $deviceArgs = @($Matches[1] -split '\s+' | Where-Object { $_ }) }
    elseif ($l -match '^#!\s*no-device') { $useDevice = $false }
    elseif ($l -match '^#!\s*config:\s*(.*)$') { Copy-Item (Join-Path $root $Matches[1].Trim()) (Join-Path $configDir "highlight.json") }
    elseif ($l -match '^#!\s*wt-settings:\s*(.*)$') { Copy-Item (Join-Path $root $Matches[1].Trim()) $env:WINSERIAL_WT_SETTINGS }
    elseif ($l -match '^#!\s*wt-state:\s*(.*)$') { Copy-Item (Join-Path $root $Matches[1].Trim()) (Join-Path $wtDir "state.json") }
    elseif ($l -match '^#!\s*wt-fragment:\s*(.*)$') {
        New-Item -ItemType Directory -Force $env:WINSERIAL_WT_FRAGMENTS_DIR | Out-Null
        Copy-Item (Join-Path $root $Matches[1].Trim()) (Join-Path $env:WINSERIAL_WT_FRAGMENTS_DIR "winserial.json")
    }
}
if ($Port) {
    $useDevice = $false
    $exeArgs = @($Port) + $exeArgs
}

$oldConfig = $env:WINSERIAL_CONFIG_DIR
$env:WINSERIAL_CONFIG_DIR = $configDir
try {
    foreach ($b in $before) {
        & $exe @b | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "winserial $($b -join ' ') failed ($LASTEXITCODE)" }
    }
}
finally {
    $env:WINSERIAL_CONFIG_DIR = $oldConfig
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
    $oldConfig = $env:WINSERIAL_CONFIG_DIR
    $env:WINSERIAL_CONFIG_DIR = $configDir
    try {
        & $driver --timeout $Timeout --log $log --script $scriptPath -- $exe @exeArgs
        $code = $LASTEXITCODE
    }
    finally {
        $env:WINSERIAL_CONFIG_DIR = $oldConfig
        Pop-Location
    }
}
finally {
    if ($device -and -not $device.HasExited) { Stop-Process -Id $device.Id -Force -ErrorAction SilentlyContinue }
    $env:WINSERIAL_WT_FRAGMENTS_DIR = $oldWtFragments
    $env:WINSERIAL_WT_SETTINGS = $oldWtSettings
    $env:WINSERIAL_LOG_DIR = $oldLogDir
}
Write-Host "Raw output saved to $log"
exit $code
