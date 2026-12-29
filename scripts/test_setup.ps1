param([Parameter(Mandatory=$true)][string]$Zip, [switch]$UseLocalScript)
$ErrorActionPreference = 'Stop'
$root = Join-Path (Join-Path $PSScriptRoot '..\build') ('setup-test-'+[Guid]::NewGuid().ToString('N'))
Expand-Archive -LiteralPath $Zip -DestinationPath $root
$setup = Join-Path $root 'Setup-PSPLibrary.ps1'
if ($UseLocalScript) { Copy-Item -LiteralPath (Join-Path $PSScriptRoot '..\plugin\Setup-PSPLibrary.ps1') -Destination $setup }
$old = Join-Path $root 'PSP\GAME\PSPLIBRARY\EBOOT.PBP'
$new = Join-Path $root 'PSP\PSPLIBRARY\EBOOT.PBP'
$game = Join-Path $root 'seplugins\GAME.TXT'
$vsh = Join-Path $root 'seplugins\VSH.TXT'
$pops = Join-Path $root 'seplugins\POPS.TXT'
$save = Join-Path $root 'PSP\SAVEDATA\PSPLIBRARY\library.db'
[IO.File]::WriteAllText($save, 'preserve')
$hash = (Get-FileHash -LiteralPath $old).Hash
$before = "ms0:/seplugins/SAMPLE.prx 1" + [char]10 + 'ms0:/seplugins/PSPLTRACKER.prx 0'
[IO.File]::WriteAllText($game, $before)
[IO.File]::WriteAllText($vsh, 'ms0:/seplugins/category_lite.prx 1')
$blocked = $false
try { & $setup -Mode Enable } catch { $blocked = $_.Exception.Message -like 'An XMB customization*' }
if (!$blocked -or [IO.File]::ReadAllText($game) -cne $before) { throw 'Conflict handling failed' }
[IO.File]::WriteAllText($vsh, 'ms0:/seplugins/other.prx 1')
& $setup -Mode Enable
$backups = Get-ChildItem (Join-Path $root 'PSP\PSPLibrary-backups') -Filter GAME.TXT -Recurse
if ([IO.File]::ReadAllText($backups[0].FullName) -cne $before) { throw 'Backup mismatch' }
& $setup -Mode Enable
if ((Test-Path -LiteralPath $old) -or (Get-FileHash -LiteralPath $new).Hash -ne $hash) { throw 'Move failed' }
foreach ($f in @($game, $pops, $vsh)) {
    $data = [IO.File]::ReadAllText($f)
    if ([regex]::Matches($data, '(?i)pspl\w+\.prx').Count -ne 1 -or
        $data -notmatch 'pspl\w+\.prx 1') { throw 'Plugin entry incorrect' }
}
if ([IO.File]::ReadAllText($game) -notmatch 'SAMPLE.prx 1' -or
    [IO.File]::ReadAllText($vsh) -notmatch 'other.prx 1') { throw 'Lost existing plugin' }
& $setup -Mode Disable
if ((Test-Path -LiteralPath $new) -or (Get-FileHash -LiteralPath $old).Hash -ne $hash -or
    [IO.File]::ReadAllText($vsh) -notmatch 'psplxmb\.prx 0' -or
    [IO.File]::ReadAllText($save) -cne 'preserve') { throw 'Restore failed' }
Write-Host 'Installer checks passed'
