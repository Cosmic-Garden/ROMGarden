# SPDX-License-Identifier: GPL-3.0-only
param([Parameter(Mandatory)][string]$Dll, [string]$Dumpbin = 'dumpbin.exe')
$ErrorActionPreference = 'Stop'
$imports = & $Dumpbin /dependents $Dll
if ($LASTEXITCODE) { throw 'Cannot inspect Azahar DLL.' }
$dependencies = @($imports -match '^\s+\S+\.dll\s*$')
if (!$dependencies.Count) { throw 'Empty import table.' }
foreach ($item in $dependencies) {
    if ($item.Trim() -notmatch '^(bcrypt|kernel32|shell32|ole32|msvcp140(_atomic_wait)?|vcruntime140(_1)?|api-ms-win-crt-[a-z0-9-]+)\.dll$') {
        throw "Unexpected Azahar dependency $item"
    }
}
$exports = & $Dumpbin /exports $Dll
if ($LASTEXITCODE) { throw 'Cannot inspect Azahar exports.' }
foreach ($name in 'retro_init','retro_run','retro_load_game','retro_serialize','retro_unserialize','retro_get_system_info') {
    if (!($exports -match "\s$name(\s|$)")) { throw "Missing $name" }
}
$binary = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Dll).Path))
if (!$binary.Contains('2127.1.1-rg-offline1')) { throw 'Expected ROMGarden offline Azahar.' }
foreach ($marker in '8.8.8.8','LibreSSL','OpenSSL','ws2_32.dll','winhttp.dll','wininet.dll','dnsapi.dll','\Users\','/Users/') {
    if ($binary.IndexOf($marker,[StringComparison]::OrdinalIgnoreCase) -ge 0) { throw "Unexpected DLL marker $marker" }
}
Write-Host 'Verified offline core identity, imports and Libretro exports.'
