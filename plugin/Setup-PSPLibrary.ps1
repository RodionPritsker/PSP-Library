# Windows PowerShell 5.1 or later. Run from the extracted Memory Stick root.
[CmdletBinding()]
param([ValidateSet('Menu', 'Enable', 'Disable', 'Direct')][string]$Mode = 'Menu')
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

# CXMB stores a trailing directory of 64-byte paths followed by offset and size.
# Read only that table. Accept visual resources without relying on a particular theme name.
function Test-LibraryTheme {
    $conf = Join-Path $plugins 'cxmb\conf.txt'
    if (!(Test-Path -LiteralPath $conf -PathType Leaf)) { return $false }
    $lines = [IO.File]::ReadAllLines($conf)
    if (!$lines.Length) { return $false }
    $path = $lines[0].TrimEnd([char]0)
    if ($path -notmatch '^/PSP/THEME/([^/\\:]+\.ctf)$') { return $false }
    $theme = Join-Path $root ('PSP\THEME\' + $Matches[1])
    if (!(Test-Path -LiteralPath $theme -PathType Leaf)) { return $false }
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($theme))
    try {
        $stream = $reader.BaseStream
        if ($stream.Length -lt 100 -or $reader.ReadUInt32() -ne 0x46545000) { return $false }
        $stream.Position = 24
        $count = $reader.ReadUInt32()
        if ($count -lt 1 -or $count -gt 64) { return $false }
        $table = $stream.Length - 72 * $count
        if ($table -lt 28) { return $false }
        $stream.Position = $table
        for ($i=0; $i -lt $count; $i++) {
            $entry = $latin.GetString($reader.ReadBytes(64)).TrimEnd([char]0)
            $offset = $reader.ReadUInt32()
            $size = $reader.ReadUInt32()
            if ($entry -notmatch '^/vsh/resource/([a-z0-9_-]+\.rco|gameboot\.pmf|[0-9]{2}(-[0-9]{2})?\.bmp)$' -or
                $offset -lt 28 -or !$size -or ([long]$offset + $size) -gt $table) { return $false }
        }
        return $true
    } finally { $reader.Dispose() }
}

function Test-LibraryItemHider([string]$File) {
    $stream = [IO.File]::OpenRead($File)
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $digest = [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '')
        return $digest -eq '011DE40C72ED4B5515BB5E72DD568A14C676596DF38E29EBF463A74891E9EF68'
    } finally { $stream.Dispose(); $sha.Dispose() }
}

function Get-LibraryConflict([string]$Raw) {
    $active = @([regex]::Matches($Raw, '(?im)^[ \t]*(ms0:/[^\r\n]+?\.prx)[ \t]+1\b') |
        ForEach-Object { $_.Groups[1].Value } | Where-Object { $_ -ne 'ms0:/seplugins/psplxmb.prx' })
    if ($active -match '/(category_lite|categories_lite|xmbim|xmbctrl)\.prx$') { return 'Another XMB menu manager is active.' }
    if ($active -match '/cxmb\.prx$') {
        if (@($active -match '/cxmb\.prx$').Count -ne 1 -or
            $active -notcontains 'ms0:/seplugins/cxmb/cxmb.prx' -or !(Test-LibraryTheme)) {
            return 'Unknown CXMB layout or theme resources.'
        }
        Write-Host 'CXMB resource theme preserved.'
    }
    if ($active -match '/xmbih\.prx$') {
        # Only the 1.8 release has been reviewed for this combination.
        $ih = Join-Path $plugins 'xmbih.prx'
        $ini = Join-Path $plugins 'xmbih.ini'
        if (@($active -match '/xmbih\.prx$').Count -ne 1 -or $active[-1] -ne 'ms0:/seplugins/xmbih.prx' -or
            !(Test-Path -LiteralPath $ih -PathType Leaf) -or !(Test-Path -LiteralPath $ini -PathType Leaf) -or
            !(Test-LibraryItemHider $ih)) {
            return 'Expected XMB Item Hider 1.8 last before PSP Library.'
        }
        $section = ''
        foreach ($line in [IO.File]::ReadAllLines($ini)) {
            if ($line -match '^\s*\[([^\]]+)\]') { $section = $Matches[1] }
            if (($section -eq 'Global' -and $line -match '^\s*(HIDE_ALL|HIDE_ALL_GAME)\s*=\s*[12]\b') -or
                ($section -eq 'Game' -and $line -match '^\s*MEMORY_STICK\s*=\s*[12]\b')) {
                return 'Game or its Memory Stick item is hidden.'
            }
        }
        Write-Host 'XMB Item Hider 1.8 preserved, including hidden categories and focus.'
    }
}

function Set-LibraryEntry([string]$List, [string]$Name, [int]$Switch) {
    $file = Join-Path $plugins $List
    $raw = ''
    if (Test-Path -LiteralPath $file -PathType Leaf) {
        $raw = $latin.GetString([IO.File]::ReadAllBytes($file))
        if ($raw.Contains([char]0)) { throw "Unsupported text encoding in $List" }
        if ($raw.StartsWith($latin.GetString([byte[]](239,187,191)))) { $raw = $raw.Substring(3) }
    }
    $entry = "ms0:/seplugins/$Name.prx"
    $pattern = '(?im)^[ \t]*'+[regex]::Escape($entry)+'[ \t]+[01][ \t]*(?:\r?\n|$)'
    $raw = [regex]::Replace($raw, $pattern, '')
    if ($raw.Length -and !$raw.EndsWith([string][char]10)) { $raw += $newline }
    return $latin.GetBytes($raw + $entry + ' ' + $Switch + $newline)
}

try {
    if ($interactive) {
        Write-Host "PSP Library 1.4.1 / Street 6.60 PRO-C / $root"
        Write-Host '1 = enable XMB + tracker, keep the Memory Stick fallback (recommended)'
        Write-Host '2 = restore normal launcher only'
        Write-Host '3 = hide normal launcher ONLY after a successful XMB launch'
        $choice = Read-Host 'Select 1, 2 or 3 (any other key cancels)'
        if ($choice -eq '1') { $Mode = 'Enable' }
        elseif ($choice -eq '2') { $Mode = 'Disable' }
        elseif ($choice -eq '3') { $Mode = 'Direct' }
        else { return }
    }
    $enable = $Mode -ne 'Disable'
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
    Assert-LibraryFolder $source
    $updates = @{}
    if ($enable) {
        foreach ($name in @('pspltracker.prx','psplxmb.prx')) {
            if (!(Test-Path -LiteralPath (Join-Path $plugins $name) -PathType Leaf)) { throw "Missing $name" }
        }
        $vsh = Join-Path $plugins 'VSH.TXT'
        $raw = if (Test-Path -LiteralPath $vsh) { [IO.File]::ReadAllText($vsh) } else { '' }
        if ($Mode -eq 'Direct' -and $raw -notmatch '(?im)^[ \t]*ms0:/seplugins/psplxmb\.prx[ \t]+1\b') {
            throw 'Enable option 1 and verify the XMB shortcut first.'
        }
        $conflict = Get-LibraryConflict $raw
        if ($conflict) {
            Write-Warning "$conflict Keeping the regular launcher and tracker."
            $enable = $false
        }
        foreach ($list in @('GAME.TXT','POPS.TXT')) {
            $updates[$list] = [byte[]](Set-LibraryEntry $list 'pspltracker' 1)
        }
    }
    $target = if ($enable -and $Mode -eq 'Direct') { $direct } else { $normal }
    if ($enable -or $Mode -eq 'Disable' -or $raw -match '(?im)^[ \t]*ms0:/seplugins/psplxmb\.prx[ \t]+1\b') {
        $updates['VSH.TXT'] = [byte[]](Set-LibraryEntry 'VSH.TXT' 'psplxmb' ([int]$enable))
    }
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
    if ($enable) { Write-Host 'XMB shortcut enabled. Check Game > PSP Library after reboot.' }
    else { Write-Host 'Use Game > Memory Stick > PSP Library.' }
    Write-Host "Done. App in $target"
    Write-Host "Previous lists saved in $backup. Safely eject and fully restart your PSP."
} catch {
    Write-Host $_.Exception.Message -ForegroundColor Red
    throw
} finally {
    if ($interactive) { Read-Host 'Enter to close' | Out-Null }
}
