# Windows PowerShell 5.1 or later. Run from the extracted Memory Stick root.
[CmdletBinding()]
param([ValidateSet('Menu', 'Enable', 'Disable')][string]$Mode = 'Menu')
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$plugins = Join-Path $root 'seplugins'
$normal = Join-Path $root 'PSP\GAME\PSPLIBRARY'
$direct = Join-Path $root 'PSP\PSPLIBRARY'
$interactive = $Mode -eq 'Menu'
$latin = [Text.Encoding]::GetEncoding(28591)
$newline = [Environment]::NewLine

function Assert-LibraryFolder([string]$Folder) {
    $file = Join-Path $Folder 'EBOOT.PBP'
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing $file" }
    $stream = [IO.File]::OpenRead($file)
    try {
        $header = New-Object byte[] 1024
        $count = $stream.Read($header, 0, $header.Length)
        if ($count -lt 40 -or [BitConverter]::ToUInt32($header, 0) -ne 0x50425000 -or
            !$latin.GetString($header).Contains('PSP Library')) { throw "Unexpected app in $Folder" }
    } finally { $stream.Dispose() }
}

function Set-LibraryEntry([string]$List, [string]$Name, [int]$Switch) {
    $file = Join-Path $plugins $List
    $raw = ''
    if (Test-Path -LiteralPath $file -PathType Leaf) {
        $raw = $latin.GetString([IO.File]::ReadAllBytes($file))
        if ($raw.Contains([char]0)) { throw "Unsupported text encoding in $List" }
        if ($raw.StartsWith($latin.GetString([byte[]](239,187,191)))) { $raw = $raw.Substring(3) }
    }
    if ($List -eq 'VSH.TXT' -and $Switch -eq 1 -and
        $raw -match '(?im)^[ \t]*ms0:/[^\r\n]*/(category_lite|categories_lite|xmbim|xmbih|cxmb)\.prx[ \t]+1\b') {
        throw 'An XMB customization is enabled. Keep the regular launcher or disable the conflicting plugin first.'
    }
    $entry = "ms0:/seplugins/$Name.prx"
    $pattern = '(?im)^[ \t]*'+[regex]::Escape($entry)+'[ \t]+[01][ \t]*(?:\r?\n|$)'
    $raw = [regex]::Replace($raw, $pattern, '')
    if ($raw.Length -and !$raw.EndsWith([string][char]10)) { $raw += $newline }
    return $latin.GetBytes($raw + $entry + ' ' + $Switch + $newline)
}

try {
    if ($interactive) {
        Write-Host "PSP Library 1.1 / Street 6.60 PRO-C / $root"
        $choice = Read-Host '1 = enable XMB and tracker, 2 = restore normal launcher, any other key = cancel'
        if ($choice -eq '1') { $Mode = 'Enable' }
        elseif ($choice -eq '2') { $Mode = 'Disable' }
        else { return }
    }
    $enable = $Mode -eq 'Enable'
    foreach ($path in @('PSP', 'PSP\GAME', 'PSP\GAME\PSPLIBRARY', 'PSP\PSPLIBRARY',
                         'PSP\PSPLibrary-backups', 'seplugins')) {
        $item = Join-Path $root $path
        if ((Test-Path -LiteralPath $item) -and
            ((Get-Item -LiteralPath $item -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Unexpected link at $item"
        }
    }
    if ((Test-Path -LiteralPath $normal) -and (Test-Path -LiteralPath $direct)) {
        throw 'Two app folders exist. Back up the earlier one outside the card first.'
    }
    $source = if (Test-Path -LiteralPath $normal) { $normal } else { $direct }
    $target = if ($enable) { $direct } else { $normal }
    Assert-LibraryFolder $source
    $updates = @{}
    if ($enable) {
        foreach ($name in @('pspltracker.prx','psplxmb.prx')) {
            if (!(Test-Path -LiteralPath (Join-Path $plugins $name) -PathType Leaf)) { throw "Missing $name" }
        }
        foreach ($list in @('GAME.TXT','POPS.TXT')) {
            $updates[$list] = [byte[]](Set-LibraryEntry $list 'pspltracker' 1)
        }
    }
    $updates['VSH.TXT'] = [byte[]](Set-LibraryEntry 'VSH.TXT' 'psplxmb' ([int]$enable))
    $backup = Join-Path $root ('PSP\PSPLibrary-backups\' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
    [IO.Directory]::CreateDirectory($backup) | Out-Null
    $changed = @()
    foreach ($list in $updates.Keys) {
        $file = Join-Path $plugins $list
        if (Test-Path -LiteralPath $file) {
            if (!(Test-Path -LiteralPath $file -PathType Leaf) -or
                ((Get-Item -LiteralPath $file -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                throw "Invalid list $file"
            }
            [IO.File]::Copy($file, (Join-Path $backup $list))
        }
    }
    try {
        foreach ($list in $updates.Keys) {
            $file = Join-Path $plugins $list
            $changed += $list
            [IO.File]::WriteAllBytes($file, $updates[$list])
            if ([Convert]::ToBase64String([IO.File]::ReadAllBytes($file)) -cne
                [Convert]::ToBase64String($updates[$list])) { throw "Write failed for $list" }
        }
        if ($source -ne $target) {
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target)) | Out-Null
            [IO.Directory]::Move($source, $target)
        }
    } catch {
        foreach ($list in $changed) {
            $before = Join-Path $backup $list
            $file = Join-Path $plugins $list
            if (Test-Path -LiteralPath $before) { [IO.File]::Copy($before, $file, $true) }
            elseif (Test-Path -LiteralPath $file -PathType Leaf) { [IO.File]::Move($file, "$before.new") }
        }
        throw
    }
    Write-Host "Done. App in $target"
    Write-Host "Previous lists saved in $backup. Safely eject and fully restart your PSP."
} catch {
    Write-Host $_.Exception.Message -ForegroundColor Red
    throw
} finally {
    if ($interactive) { Read-Host 'Enter to close' | Out-Null }
}
