# Windows PowerShell 5.1+. Run from the card root. No ROM bytes are uploaded.
[CmdletBinding()]
param([string]$Root, [string]$RomFolder, [switch]$NoPause)
$ErrorActionPreference = 'Stop'
if (!$Root) { $Root = $PSScriptRoot }
$Root = (Resolve-Path -LiteralPath $Root).Path
if (!$RomFolder) { $RomFolder = $Root }
$save = Join-Path $Root 'PSP\SAVEDATA\PSPLIBRARY'
$icons = Join-Path $save 'icons'
$index = Join-Path $save 'roms.tsv'
if (!(Test-Path -LiteralPath $save -PathType Container)) { throw 'PSP Library save directory missing.' }
$systems = @{ GBA='Game Boy Advance'; GB='Game Boy'; GBC='Game Boy Color'
              NES='Nintendo Entertainment System'; SNES='Super Nintendo Entertainment System' }
$types = @{ '.gba'='GBA'; '.gb'='GB'; '.gbc'='GBC'; '.nes'='NES'; '.sfc'='SNES'; '.smc'='SNES' }
$utf8 = [Text.UTF8Encoding]::new($false)
$entries = @{}
$catalogs = @{}
$raw = 'https://raw.githubusercontent.com'
Add-Type -AssemblyName System.Net.Http
$http = [Net.Http.HttpClient]::new()
$http.Timeout = [TimeSpan]::FromSeconds(20)
$http.MaxResponseContentBufferSize = 8MB

# Match rom_identity in the PSP tracker, including the little-endian file size.
if (!('LibraryRomSample' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.IO;
public static class LibraryRomSample {
    public static byte[] Read(string path) {
        using (var file = File.OpenRead(path)) {
            long length = file.Length;
            if (length == 0 || length > uint.MaxValue) throw new IOException("Invalid ROM size");
            byte[] data = new byte[4 + (int)Math.Min(length, 8192)];
            Array.Copy(BitConverter.GetBytes((uint)length), data, 4);
            using (var reader = new BinaryReader(file)) {
                if (length > 8192) {
                    if (reader.Read(data, 4, 4096) != 4096) throw new EndOfStreamException();
                    file.Position = length - 4096;
                    if (reader.Read(data, 4100, 4096) != 4096) throw new EndOfStreamException();
                } else if (reader.Read(data, 4, (int)length) != length) throw new EndOfStreamException();
            }
            return data;
        }
    }
    public static string Key(byte[] bytes) {
        uint crc = uint.MaxValue;
        foreach (byte value in bytes) {
            crc ^= value;
            for (int j = 0; j < 8; j++) crc = (crc >> 1) ^ ((crc & 1) == 1 ? 0xedb88320u : 0u);
        }
        return "R" + (~crc).ToString("X8");
    }
}
'@
}

function Get-RomTitle([string]$Name) {
    $text = ($Name -replace '_',' ' -replace '\s+[\(\[].*$','' -replace '\s+',' ').Trim()
    $text = $text -replace '^Pokemon - (.+?) Version$', 'Pokemon $1'
    $text = $text.Normalize([Text.NormalizationForm]::FormD) -replace '\p{Mn}', ''
    $text = ($text -replace '[\x00-\x1f|]', ' ').Trim()
    while ($utf8.GetByteCount($text) -ge 64) { $text = $text.Substring(0,$text.Length-1) }
    return $text.Trim()
}

function Get-RomCatalog([string]$Platform) {
    if ($catalogs.ContainsKey($Platform)) { return $catalogs[$Platform] }
    $db = @{ hash=@{}; serial=@{}; name=@{} }
    $catalogs[$Platform] = $db
    $dat = [Uri]::EscapeDataString("Nintendo - $($systems[$Platform]).dat")
    $url = "$raw/libretro/libretro-database/master/metadat/no-intro/$dat"
    $text = $http.GetStringAsync($url).GetAwaiter().GetResult()
    foreach ($row in [regex]::Matches($text,'(?ms)^game \(\r?\n\s*name "([^"]+)"(.*?)^\)')) {
        $name = $row.Groups[1].Value
        $meta = $row.Groups[2].Value
        if ($meta -match '\bsha1 ([A-Fa-f0-9]{40})\b') { $db.hash[$Matches[1]] = $name }
        if ($name -match '\((Proto|Sample|Beta|Demo|Aftermarket|Pirate|Unl)\b') { continue }
        $title = Get-RomTitle $name
        $db.name[$title] = if ($db.name.ContainsKey($title)) { $null } else { $name }
        if ($meta -match '\bserial "([A-Z0-9]{4})"') {
            $code = $Matches[1]
            if (!$db.serial.ContainsKey($code)) { $db.serial[$code] = $name }
            elseif ($db.serial[$code] -and (Get-RomTitle $db.serial[$code]) -ne $title) { $db.serial[$code] = $null }
        }
    }
    if (!$db.hash.Count) { throw 'No catalog records found.' }
    return $db
}

function Save-RomFile([string]$Path, [byte[]]$Bytes) {
    $tmp = "$Path.$([Guid]::NewGuid().ToString('N')).tmp"
    $old = "$Path.bak"
    [IO.File]::WriteAllBytes($tmp, $Bytes)
    try {
        if ([IO.File]::Exists($Path)) {
            if ($Path -ne $index) { return }
            if ([IO.File]::Exists($old)) { throw "Check previous backup at $old" }
            [IO.File]::Move($Path,$old)
            try { [IO.File]::Move($tmp,$Path) }
            catch { [IO.File]::Move($old,$Path); throw }
            [IO.File]::Delete($old)
        } else { [IO.File]::Move($tmp,$Path) }
    } finally { if ([IO.File]::Exists($tmp)) { [IO.File]::Delete($tmp) } }
}

function Sync-Rom([IO.FileInfo]$File, [string]$Platform) {
    $sample = [LibraryRomSample]::Read($File.FullName)
    $id = [LibraryRomSample]::Key($sample)
    $key = $Platform + ':' + $id
    $cover = Join-Path $icons "$Platform-$id.png"
    if ($entries[$key] -and [IO.File]::Exists($cover)) { return }
    $db = Get-RomCatalog $Platform
    $stream = $File.OpenRead()
    $hasher = [Security.Cryptography.SHA1]::Create()
    try { $sha = [BitConverter]::ToString($hasher.ComputeHash($stream)).Replace('-','') }
    finally { $stream.Dispose(); $hasher.Dispose() }
    $name = $db.hash[$sha]
    # Fan translations often keep the four-byte cartridge serial.
    if (!$name -and $Platform -eq 'GBA' -and $sample.Length -ge 180) {
        $serial = [Text.Encoding]::ASCII.GetString($sample,176,4)
        $name = $db.serial[$serial]
    }
    $title = Get-RomTitle $File.BaseName
    if (!$name) { $name = $db.name[$title] }
    if (!$name) { Write-Warning "No unique match for $($File.Name)"; return }
    $title = Get-RomTitle $name
    if (!$title) { return }
    $entries[$key] = $title
    Write-Output "$key -> $title"
    if ([IO.File]::Exists($cover)) { return }
    $repo = ('Nintendo - ' + $systems[$Platform]).Replace(' ','_')
    $png = [Uri]::EscapeDataString(($name -replace '[&*/:"<>?\x5c|]', '_') + '.png')
    $url = "$raw/libretro-thumbnails/$repo/master/Named_Boxarts/$png"
    $bytes = $http.GetByteArrayAsync($url).GetAwaiter().GetResult()
    if ($bytes.Length -lt 45 -or $bytes.Length -gt 3MB -or
        [BitConverter]::ToString($bytes,0,8) -ne '89-50-4E-47-0D-0A-1A-0A' -or
        [BitConverter]::ToString($bytes,$bytes.Length-8,8) -ne '49-45-4E-44-AE-42-60-82') {
        throw 'Invalid PNG response'
    }
    Save-RomFile $cover $bytes
}

try {
    [IO.Directory]::CreateDirectory($icons) | Out-Null
    $prior = ''
    if ([IO.File]::Exists($index)) {
        $prior = [IO.File]::ReadAllText($index,$utf8)
        foreach ($line in ($prior -split '\r?\n')) {
            if (!$line) { continue }
            if ($line -notmatch '^((?:GBA|GBC|GB|NES|SNES):R[0-9A-F]{8})\t([^\t|]+)$') { throw 'Invalid roms.tsv' }
            $entries[$Matches[1]] = $Matches[2]
        }
    }
    Get-ChildItem -LiteralPath $RomFolder -Recurse -File -ErrorAction Continue |
        Where-Object { $types.ContainsKey($_.Extension) -and !($_.Attributes -band [IO.FileAttributes]::ReparsePoint) } |
        ForEach-Object {
            try { Sync-Rom $_ $types[$_.Extension] }
            catch { Write-Warning $_.Exception.Message }
        }
    $lines = foreach ($key in ($entries.Keys | Sort-Object)) { $key + [char]9 + $entries[$key] }
    $output = ($lines -join [char]10) + [char]10
    if ($entries.Count -and $output -cne $prior) { Save-RomFile $index $utf8.GetBytes($output) }
    Write-Output "Catalog entries: $($entries.Count)"
} finally {
    $http.Dispose()
    if (!$NoPause) { Read-Host 'Press Enter to close' | Out-Null }
}
