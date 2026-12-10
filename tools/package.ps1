# Makes the release (section 13, Files on disk): a folder with RestaurantManager.exe and everything it needs,
# gathered by windeployqt, the licence notices and a README, zipped. RMKeygen.exe, the vendor's private key and
# the key generator's log are never included.
#
# Run from anywhere:  powershell -ExecutionPolicy Bypass -File tools\package.ps1
# The program must already be built in build\ (see CLAUDE.md). The result is dist\RestaurantManager-<version>.zip.

param(
    [string]$Version = "2.0.0",
    [string]$Qt = "C:\Qt\5.12.12\mingw73_64",
    [string]$MinGW = "C:\Qt\Tools\mingw730_64"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$program = Join-Path $root "build\bin\RestaurantManager.exe"
if (-not (Test-Path $program)) {
    throw "Build the program first: $program is missing."
}
$env:PATH = "$MinGW\bin;$Qt\bin;$env:PATH"

$name = "RestaurantManager-$Version"
$dist = Join-Path $root "dist"
$folder = Join-Path $dist $name
if (Test-Path $folder) { Remove-Item -Recurse -Force $folder }
New-Item -ItemType Directory -Force $folder | Out-Null

Copy-Item $program $folder
& "$Qt\bin\windeployqt.exe" --release --compiler-runtime --no-translations --no-system-d3d-compiler `
    --no-opengl-sw --no-angle --no-quick-import (Join-Path $folder "RestaurantManager.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed." }
# Only the SQLite driver is used.
Get-ChildItem (Join-Path $folder "sqldrivers") -Filter "*.dll" | Where-Object { $_.Name -ne "qsqlite.dll" } |
    Remove-Item -Force

# Qt finds its plugins in the folders windeployqt made next to the program. The Qt5Core.dll of this Qt has the
# path of the machine Qt was built on compiled in, so say so explicitly.
Set-Content -Encoding ascii (Join-Path $folder "qt.conf") "[Paths]`r`nPrefix=.`r`nPlugins=.`r`n"

# Licences: Qt (LGPL version 3, which builds on the GPL version 3), the MinGW runtime, Monocypher and SQLite.
$licences = Join-Path $folder "licences"
New-Item -ItemType Directory -Force $licences | Out-Null
Copy-Item (Join-Path $root "docs\THIRD-PARTY-NOTICES.txt") $folder
Copy-Item "$MinGW\licenses\gcc\COPYING3.LIB" (Join-Path $licences "LGPL-3.0.txt")
Copy-Item "$MinGW\licenses\gcc\COPYING3" (Join-Path $licences "GPL-3.0.txt")
Copy-Item "$MinGW\licenses\gcc\COPYING.RUNTIME" (Join-Path $licences "GCC-RUNTIME-LIBRARY-EXCEPTION.txt")
Copy-Item "$MinGW\licenses\winpthreads\COPYING" (Join-Path $licences "winpthreads.txt")
Copy-Item "$MinGW\licenses\mingw-w64\COPYING.MinGW-w64-runtime.txt" (Join-Path $licences "MinGW-w64-runtime.txt")
Copy-Item (Join-Path $root "3rdparty\monocypher\LICENCE.md") (Join-Path $licences "Monocypher.txt")
Copy-Item (Join-Path $root "docs\README-release.txt") (Join-Path $folder "README.txt")
# The words the program uses, explained for the people who use it.
Copy-Item (Join-Path $root "docs\GLOSSARY.md") (Join-Path $folder "GLOSSARY.txt")

# The texts and fonts (FR-T1, FR-T2). They are also built into the program; these copies can be edited to change
# wording or fonts without rebuilding.
$texts = Join-Path $folder "texts"
New-Item -ItemType Directory -Force $texts | Out-Null
Copy-Item (Join-Path $root "resources\texts\en.json") $texts
Copy-Item (Join-Path $root "resources\texts\en.additions.json") $texts
Copy-Item (Join-Path $root "resources\theme.json") $folder

# Nothing that belongs to the vendor or to a restaurant.
foreach ($pattern in @("RMKeygen*", "*.key", "*.rmvk", "issued_keys.csv", "restaurant.db*", "*.log")) {
    if (Get-ChildItem -Path $folder -Recurse -Filter $pattern) { throw "$pattern must not be in the release." }
}

$zip = Join-Path $dist "$name.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path $folder -DestinationPath $zip
Write-Output "Made $zip"
