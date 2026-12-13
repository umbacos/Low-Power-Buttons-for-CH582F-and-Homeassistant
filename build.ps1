param(
    [Parameter(Mandatory = $true)][string]$ZigExe,
    [Parameter(Mandatory = $true)][string]$WchBroadcasterHex
)
$ErrorActionPreference = 'Stop'
$zig = (Resolve-Path -LiteralPath $ZigExe).Path
$stock = (Resolve-Path -LiteralPath $WchBroadcasterHex).Path
$out = (New-Item -ItemType Directory -Force -Path (Join-Path $PSScriptRoot 'dist')).FullName
$clangHeaders = Join-Path (Split-Path $zig) 'lib/include'
$main = Join-Path $PSScriptRoot 'src/main.c'
$sleep = Join-Path $PSScriptRoot 'src/sleep.S'
$link = Join-Path $PSScriptRoot 'link.ld'
$hex = Join-Path $out 'PulsantiLaboratorio-CH582F-1.1.0.hex'
$target = @('-triple', 'riscv32-unknown-none', '-target-cpu', 'generic-rv32', '-target-abi', 'ilp32')
foreach ($feature in '+i', '+m', '+c', '+zicsr', '+zifencei', '-relax') {
    $target += @('-target-feature', $feature)
}

function Invoke-Zig {
    param([string[]]$Arguments)
    & $zig @Arguments | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Zig failed with exit code $LASTEXITCODE" }
}

Invoke-Zig (@('-cc1') + $target + @(
    '-emit-obj', '-mrelocation-model', 'static', '-mcmodel=medium', '-Os',
    '-ffreestanding', '-Wall', '-Wextra', '-Werror', '-isystem', $clangHeaders,
    $main, '-o', "$out/main.o"
))
Invoke-Zig (@('-cc1as') + $target + @('-filetype', 'obj', $sleep, '-o', "$out/sleep.o"))
Invoke-Zig @('ld.lld', '-m', 'elf32lriscv', '-T', $link, "-Map=$out/extension.map",
    '-o', "$out/extension.elf", "$out/main.o", "$out/sleep.o")
& python (Join-Path $PSScriptRoot 'patch_image.py') $stock "$out/extension.elf" $hex
if ($LASTEXITCODE -ne 0) { throw 'HEX generation failed' }
