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
& $setup -Mode Enable
if (!(Test-Path -LiteralPath $old) -or (Test-Path -LiteralPath $new) -or
    [IO.File]::ReadAllText($vsh) -cne 'ms0:/seplugins/category_lite.prx 1') { throw 'Conflict fallback failed' }
[IO.File]::WriteAllText($vsh, 'ms0:/seplugins/other.prx 1')
[IO.File]::WriteAllText($game, $before)
& $setup -Mode Enable
if (!(Test-Path -LiteralPath $old) -or (Test-Path -LiteralPath $new)) { throw 'Lost normal launcher' }
$backups = Get-ChildItem (Join-Path $root 'PSP\PSPLibrary-backups') -Filter GAME.TXT -Recurse
if (@($backups | Where-Object { [IO.File]::ReadAllText($_.FullName) -ceq $before }).Count -lt 2) { throw 'Backup mismatch' }
& $setup -Mode Enable
& $setup -Mode Direct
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
# Synthetic CTF directory. No personal themes or vendor assets in the test.
$themeDir = Join-Path $root 'PSP\THEME'
$cxmbDir = Join-Path $root 'seplugins\cxmb'
[IO.Directory]::CreateDirectory($themeDir) | Out-Null
[IO.Directory]::CreateDirectory($cxmbDir) | Out-Null
$theme = Join-Path $themeDir 'Different Theme.ctf'
[IO.File]::WriteAllText((Join-Path $cxmbDir 'conf.txt'), "/PSP/THEME/Different Theme.ctf`nms0")
[IO.File]::WriteAllText($vsh, 'ms0:/seplugins/cxmb/cxmb.prx 1')
foreach ($asset in @('sysconf_plugin.rco','01-12.bmp','vshmain.prx','../bad.rco')) {
    $data = New-Object byte[] 104
    [BitConverter]::GetBytes(0x46545000).CopyTo($data,0)
    $data[24] = 1
    [Text.Encoding]::ASCII.GetBytes("/vsh/resource/$asset").CopyTo($data,32)
    $data[96] = 28
    $data[100] = 4
    [IO.File]::WriteAllBytes($theme,$data)
    & $setup -Mode Enable
    $expect = $asset -in @('sysconf_plugin.rco','01-12.bmp')
    $enabled = [IO.File]::ReadAllText($vsh) -match 'psplxmb\.prx 1'
    if ($expect -ne $enabled -or [IO.File]::ReadAllText($vsh) -notmatch 'cxmb\.prx 1') { throw "Theme gate failed for $asset" }
    if ([Convert]::ToBase64String($data) -cne [Convert]::ToBase64String([IO.File]::ReadAllBytes($theme))) { throw 'Theme modified' }
}
Write-Host 'Installer checks passed'
