# SPDX-License-Identifier: GPL-3.0-only
# Original ARM 3DSX fixture. The last request proves that HTTP returned too.
param([Parameter(Mandatory)][string]$Package)
$ErrorActionPreference='Stop'
$arm = [int[]]@(
    0xe28f104c, # Address of srv:
    0xef00002d, # ConnectToPort
    0xe1a05001, # Keep service handle
    0xee1d4f70, # Read TLS
    0xe2844080, # IPC buffer
    0xe28f6040, # Address of soc:U request
    0xe89600cf, # Load six words
    0xe88400cf, # Write command buffer
    0xe1a00005, # Service handle
    0xef000032, # SendSyncRequest
    0xe28f6044, # Address of http:C request
    0xe89600cf, # Load six words
    0xe88400cf, # Write command buffer
    0xe1a00005, # Service handle
    0xef000032, # SendSyncRequest
    0xe28f6018, # Address of soc:U request
    0xe89600cf, # Load six words
    0xe88400cf, # Write command buffer
    0xe1a00005, # Service handle
    0xef000032, # SendSyncRequest
    0xeafffffe, # Idle
    0x3a767273, # srv:
    0x00000000, # Terminator
    0x00050100, # GetServiceHandle
    0x3a636f73, # Service name
    0x00000055,
    0x00000005, # Length
    0x00000000, # Wait for service
    0x00000000, # Padding
    0x00050100, # GetServiceHandle
    0x70747468, # Service name
    0x0000433a,
    0x00000006, # Length
    0x00000000, # Wait for service
    0x00000000 # Padding
)
$root=(Resolve-Path $Package).Path
$probe=Join-Path $root "offline-$([guid]::NewGuid()).3dsx"
$old=$env:ROMGARDEN_TEST_SERVICES
try {
    $header=[int[]]@(0x58534433,0x00080020,0,0,($arm.Length*4),0,0,0,0,0,0,0,0,0)
    $words=[int[]]($header+$arm)
    $bytes=New-Object byte[] ($words.Length*4)
    [Buffer]::BlockCopy($words,0,$bytes,0,$bytes.Length)
    [IO.File]::WriteAllBytes($probe,$bytes)
    $env:ROMGARDEN_TEST_SERVICES='1'
    $log="$probe.log"
    $p=Start-Process "$root/ROMGarden.3DS.exe" -ArgumentList ('"'+$probe+'" --smoke') -WorkingDirectory $root -PassThru -WindowStyle Hidden -RedirectStandardError $log
    $null=$p.Handle
    if (!$p.WaitForExit(45000)) { $p.Kill(); throw 'Offline probe timed out.' }
    $p.WaitForExit()
    $events=@(Get-Content $log) -match '^Offline service unavailable: '
    if ($p.ExitCode -or ($events -join ',') -ne 'Offline service unavailable: soc:U,Offline service unavailable: http:C,Offline service unavailable: soc:U') {
        throw "Guest network rejection failed ($($p.ExitCode)): $events"
    }
    Write-Host 'Guest socket and HTTP requests denied without waiting.'
} finally {
    $env:ROMGARDEN_TEST_SERVICES=$old
    Remove-Item -LiteralPath $probe,"$probe.log" -ErrorAction SilentlyContinue
}
