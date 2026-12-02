param(
    [ValidateSet("Release", "Debug")]
    [string]$Config = "Release"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path

cmake -S $root -B "$root/build" -A x64
cmake --build "$root/build" --config $Config --parallel

Write-Host ""
Write-Host "built -> $root/build/$Config/ripcord.exe"
