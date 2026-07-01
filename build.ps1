# build.ps1 - Convenience build script for Windows / MinGW.
#   .\build.ps1          builds mdb.exe
#   .\build.ps1 -Run     builds, then launches the REPL
#   .\build.ps1 -Demo    builds, then runs demo.sql
param(
    [switch]$Run,
    [switch]$Demo
)

$ErrorActionPreference = "Stop"
$src = Get-ChildItem -Path "src" -Filter *.cpp | ForEach-Object { $_.FullName }

Write-Host "Compiling $($src.Count) source files..."
& g++ -std=c++14 -O2 -Wall -Wextra $src -o mdb.exe
if ($LASTEXITCODE -ne 0) { throw "build failed" }
Write-Host "Built mdb.exe"

if ($Demo) { Get-Content demo.sql | & .\mdb.exe demo_data }
elseif ($Run) { & .\mdb.exe }
