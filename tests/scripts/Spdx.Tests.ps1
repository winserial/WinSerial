# SPDX-License-Identifier: MIT
# Checks that every source and script file says its license in its first lines
# ("SPDX-License-Identifier: MIT", docs/PLAN.md section 9.1). Every file is MIT: code from
# another license must not come back without a decision.
#   pwsh -NoProfile -File tests\scripts\Spdx.Tests.ps1
$root = Resolve-Path (Join-Path $PSScriptRoot '..\..')
$dirs = 'src', 'tests', 'scripts', 'cmake', 'installer', 'tools' | ForEach-Object { Join-Path $root $_ } | Where-Object { Test-Path $_ }
$files = Get-ChildItem -Path $dirs -Recurse -File -Include *.cpp, *.h, *.rc, *.in, *.manifest, *.ps1, *.psm1, *.iss, CMakeLists.txt
$files += Get-Item (Join-Path $root 'CMakeLists.txt')

$failed = 0
foreach ($f in $files) {
    $head = (Get-Content -Path $f.FullName -TotalCount 5) -join "`n"
    if ($head -notmatch 'SPDX-License-Identifier: MIT\b') {
        $failed++
        Write-Host "FAIL $($f.FullName): no 'SPDX-License-Identifier: MIT' line in the first 5 lines" -ForegroundColor Red
    }
}
Write-Host "$($files.Count - $failed)/$($files.Count) files have the MIT license line"
exit ([int]($failed -gt 0))
