# SPDX-License-Identifier: GPL-3.0-only
# For private testing only. Never add Local3DS to source or distribution archives.
param([Parameter(Mandatory)][string]$Archive,[Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference = 'Stop'
if ((Get-FileHash -LiteralPath $Archive).Hash -ne 'ec69549178fe097c26f9a9146f57585ae0134e57f9f3d7ccb2309168d2d6659e') {
    throw 'Expected Azahar 2127.1.1 unified source.'
}
$folder = New-Item -ItemType Directory -Path "$Destination/Local3DS"
if (!('GardenLocalData' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
public static class GardenLocalData {
    public static byte[] Parse(string input) {
        var bytes = new List<byte>();
        for (int i = input.IndexOf('{'); i >= 0 && i + 3 < input.Length; ++i) {
            if (input[i] == '}') break;
            if (input[i] == '0' && input[i+1] == 'x') {
                bytes.Add(Convert.ToByte(input.Substring(i+2,2),16));
                i += 3;
            }
        }
        if (bytes.Count == 0) throw new FormatException();
        return bytes.ToArray();
    }
}
'@
}
$temp = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString('N')))
$names = 'shared_font','country_list','bad_word_list'
$paths = $names | ForEach-Object { "azahar-unified-source-2127.1.1/externals/open_source_archives/include/$_.app.romfs.h" }
try {
    tar.exe -xf $Archive -C $temp.FullName --strip-components 4 @paths
    if ($LASTEXITCODE) { throw 'Optional data extraction failed.' }
    foreach ($name in $names) {
        $header = [IO.File]::ReadAllText("$temp/$name.app.romfs.h")
        [IO.File]::WriteAllBytes("$folder/$name.romfs",[GardenLocalData]::Parse($header))
    }
} finally {
    foreach ($name in $names) { Remove-Item -LiteralPath "$temp/$name.app.romfs.h" -ErrorAction SilentlyContinue }
    [IO.Directory]::Delete($temp.FullName)
}
