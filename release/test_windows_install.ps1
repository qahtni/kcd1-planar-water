# Tests for Install-/Uninstall-Windows.bat against fake game folders in a temp folder.
#   powershell -ExecutionPolicy Bypass -File test_windows_install.ps1 BUILT_FOLDER [install|search]
# The two parts are independent and can run at the same time.
# No real game is touched: the search is tested on a copy of the script that looks in test places only
# (its Steam and GOG registry keys and ProgramData are replaced), the rest gets the fake folder as argument.
param([string]$Pkg, [string]$Part = 'all')
$ErrorActionPreference = 'Stop'; $script:P = 0; $script:F = 0
$T = Join-Path $env:TEMP ('pwr-test-' + [guid]::NewGuid().ToString('N').Substring(0, 8)); New-Item -ItemType Directory $T | Out-Null
$K = 'HKCU:\Software\PWRInstallTest'
function Check($n, $c) { if ($c) { $script:P++; "  ok   $n" } else { $script:F++; "  FAIL $n"; ($script:Out -split "`r?`n" | Select-Object -Last 14 | ForEach-Object { "       | $_" }) } }
function Game($d, $bin = 'Bin\Win64', $cache = 226389373) {
  New-Item -ItemType Directory -Force "$d\$bin", "$d\Engine", "$d\Data" | Out-Null; Set-Content "$d\$bin\KingdomCome.exe" x
  if ($cache) { Sparse "$d\Engine\shadercache.pak" $cache }
}
function Sparse($f, $n) { cmd /c "fsutil file createnew `"$f`" $n >nul" }
function Run($bat, $arg) {   # through a small batch file: PowerShell's own quoting breaks on such paths
  $a = if ($arg) { " `"$arg`"" } else { '' }
  $l = "@`"$bat`"$a <nul >`"$T\out.txt`" 2>&1"   # percent signs and &: started directly, "cmd /c" would read them again
  if ($l -match "[%&]") { Set-Content "$T\run.bat" $l.Replace('%', '%%') } else {
  Set-Content "$T\run.bat" "@cmd /c `"`"$bat`"$a`" <nul >`"$T\out.txt`" 2>&1" }
  & "$T\run.bat"; $script:RC = $LASTEXITCODE; $script:Out = [IO.File]::ReadAllText("$T\out.txt")
}
function Size($f) { if (Test-Path $f) { (Get-Item $f).Length } else { -1 } }
try {
  $In = "$Pkg\Install-Windows.bat"; $asi = 'PlanarWaterReflections.asi'
  if ($Part -ne 'search') {
  'Install and uninstall:'
  $g = "$T\a b (x86)\KCD"; Game $g; Run $In $g
  Check 'installs' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\$asi") -and (Test-Path "$g\Bin\Win64\version.dll") -and (Test-Path "$g\Bin\Win64\dinput8.dll") -and (Test-Path "$g\Mods\PlanarWaterReflections\Data\PlanarWaterReflections.pak"))
  Check 'shader cache untouched' ((Size "$g\Engine\shadercache.pak") -eq 226389373 -and -not (Test-Path "$g\Engine\shadercache.pak.original"))
  Run "$g\PlanarWaterReflections-Uninstall.bat"
  Check 'uninstall from the game folder removes everything' (-not (Test-Path "$g\Bin\Win64\$asi") -and -not (Test-Path "$g\Bin\Win64\version.dll") -and -not (Test-Path "$g\Bin\Win64\dinput8.dll") -and -not (Test-Path "$g\Mods\PlanarWaterReflections") -and -not (Test-Path "$g\PlanarWaterReflections-Uninstall.bat"))
  Set-Content "$g\Bin\Win64\Other.asi" x; Set-Content "$g\Bin\Win64\dinput8.dll" other; Set-Content "$g\Mods\mod_order.txt" "A`r`nB"; Run $In $g
  Check 'mod_order.txt gets the line, foreign dinput8.dll kept' ($RC -eq 0 -and ((Get-Content "$g\Mods\mod_order.txt") -join ',') -eq 'A,B,PlanarWaterReflections' -and (Get-Content "$g\Bin\Win64\dinput8.dll") -eq 'other')
  Run "$Pkg\Uninstall-Windows.bat" $g
  Check 'uninstall leaves the loader for another plugin' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\version.dll") -and ((Get-Content "$g\Mods\mod_order.txt") -join ',') -eq 'A,B')
  $g = "$T\lf"; Game $g; New-Item -ItemType Directory "$g\Mods" | Out-Null; [IO.File]::WriteAllText("$g\Mods\mod_order.txt", "A & B (x)`nPlanarWaterReflections`nC"); Run $In $g
  Check 'mod_order.txt with Linux line ends: listed once' ($RC -eq 0 -and @((Get-Content "$g\Mods\mod_order.txt") -eq 'PlanarWaterReflections').Count -eq 1)
  Run "$g\PlanarWaterReflections-Uninstall.bat"; Check '  and the uninstaller takes only its own line out' (((Get-Content "$g\Mods\mod_order.txt") -join ',') -eq 'A & B (x),C')
  $g = "$T\two"; Game $g; New-Item -ItemType Directory -Force "$g\Mods\Old one\Data" | Out-Null; Set-Content "$g\Mods\Old one\Data\PlanarWaterReflections.pak" old; Copy-Item -Recurse $Pkg "$g\Mods\PWR new"; Run "$g\Mods\PWR new\Install-Windows.bat" $g
  Check 'unpacked in Mods next to an older copy: refuses and names it' ($RC -eq 1 -and $Out -match 'Mods\\Old one' -and -not (Test-Path "$g\Bin\Win64\$asi"))
  Remove-Item -Recurse "$g\Mods\Old one"; Run "$g\Mods\PWR new\Install-Windows.bat" $g; Check '  without the older copy: installs' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\$asi"))
  'Settings:'
  $g = "$T\ini"; Game $g; Set-Content "$g\Bin\Win64\PlanarWaterReflections.ini" 'ViewDistance=0.7'; Run $In $g
  Check 'the settings of the player stay on an update' ($RC -eq 0 -and (Get-Content "$g\Bin\Win64\PlanarWaterReflections.ini") -eq 'ViewDistance=0.7')
  Run "$Pkg\Uninstall-Windows.bat" $g; Check '  uninstall removes them' ($RC -eq 0 -and -not (Test-Path "$g\Bin\Win64\PlanarWaterReflections.ini"))
  $g = "$T\fresh"; Game $g; Run $In $g; Check 'fresh install brings the settings file' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\PlanarWaterReflections.ini"))
  $g = "$T\links"; Game $g; New-Item -ItemType Directory "$T\store" | Out-Null; Set-Content "$T\store\a" 'mine'
  $u = [IO.File]::ReadAllBytes("$Pkg\install\version.dll"); $u[$u.Length - 1] = $u[$u.Length - 1] -bxor 1; [IO.File]::WriteAllBytes("$T\store\b", $u); $ual = (Get-FileHash "$Pkg\install\version.dll").Hash
  New-Item -ItemType HardLink -Path "$g\Bin\Win64\$asi" -Target "$T\store\a" | Out-Null; New-Item -ItemType HardLink -Path "$g\Bin\Win64\version.dll" -Target "$T\store\b" | Out-Null; Run $In $g
  Check 'hard links at the plugin and loader places: replaced, the files behind them untouched' ($RC -eq 0 -and (Get-Content "$T\store\a") -eq 'mine' -and (Get-FileHash "$T\store\b").Hash -ne $ual -and (Get-FileHash "$g\Bin\Win64\version.dll").Hash -eq $ual -and (Size "$g\Bin\Win64\$asi") -gt 1000)
  $g = "$T\100% game %TEMP% x"; Game $g; Run $In $g
  Check 'folder with percent signs: installs' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\$asi") -and (Test-Path "$g\Mods\PlanarWaterReflections\Data\PlanarWaterReflections.pak"))
  Run $In $g; Check '  a second time' ($RC -eq 0)
  Run "$g\PlanarWaterReflections-Uninstall.bat"; Check '  and uninstalls' (-not (Test-Path "$g\Bin\Win64\$asi") -and -not (Test-Path "$g\Bin\Win64\version.dll") -and -not (Test-Path "$g\Mods\PlanarWaterReflections"))
  $g = "$T\merged"; Game $g; $m = "$g\Mods\Water & Merged"; New-Item -ItemType Directory -Force "$m\Data" | Out-Null; Set-Content "$m\Data\PlanarWaterReflections.pak" x; Set-Content "$m\Data\Other.pak" keep; Set-Content "$m\mod.manifest" theirs; Set-Content "$m\README.txt" theirs; Set-Content "$g\Mods\mod_order.txt" 'A'; Run $In $g
  Check 'folder name with an ampersand: listed as it is' ($RC -eq 0 -and ((Get-Content "$g\Mods\mod_order.txt") -join ',') -eq 'A,Water & Merged')
  Run "$Pkg\Uninstall-Windows.bat" $g; Check '  uninstall leaves the other files of a merged folder' ($RC -eq 0 -and (Test-Path "$m\Data\Other.pak") -and -not (Test-Path "$m\Data\PlanarWaterReflections.pak"))
  Check '  and its manifest and readme' ((Get-Content "$m\mod.manifest") -eq 'theirs' -and (Get-Content "$m\README.txt") -eq 'theirs')
  Set-Content "$m\Data\PlanarWaterReflections.pak" x; Copy-Item "$Pkg\Uninstall-Windows.bat" $m; Set-Content "$g\Mods\mod_order.txt" "A`r`nWater & Merged"; Run "$m\Uninstall-Windows.bat"
  Check '  uninstall from inside a merged folder keeps its line' ($RC -eq 0 -and (Test-Path "$m\Data\Other.pak") -and -not (Test-Path "$m\Data\PlanarWaterReflections.pak") -and (Get-Content "$g\Mods\mod_order.txt") -contains 'Water & Merged')
  $g = "$T\inmods"; Game $g; New-Item -ItemType Directory "$g\Mods" | Out-Null; Copy-Item -Recurse $Pkg "$g\Mods\PWR"; Run "$g\Mods\PWR\Install-Windows.bat"; Run "$g\Mods\PWR\Uninstall-Windows.bat"
  Check 'unpacked in Mods: the uninstaller removes its own folder' (-not (Test-Path "$g\Mods\PWR"))
  $g = "$T\broken"; Game $g; Run $In $g; Remove-Item "$g\Bin\Win64\KingdomCome.exe"; Run "$g\PlanarWaterReflections-Uninstall.bat"
  Check 'uninstaller of a copy without the exe: stops, looks for no other copy' ($RC -eq 1 -and $Out -match 'in that folder')
  'Dragged folders:'
  $g = "$T\epic1"; Game $g 'Bin\Win64MasterMasterEpicPGO'; Run $In $g; Check 'Epic folder name' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64MasterMasterEpicPGO\$asi"))
  $g = "$T\epic2"; Game $g 'Bin\Win64MasterMasterEpicPGO'; Game $g; Run $In $g; Check 'Epic with a copy named Win64: the real folder' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64MasterMasterEpicPGO\$asi") -and -not (Test-Path "$g\Bin\Win64\$asi"))
  $g = "$T\bak"; Game $g; Game $g 'Bin\Win64 - Copy'; Game $g 'Bin\A backup'; Run $In $g; Check 'Win64 with backups next to it' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\$asi") -and -not (Test-Path "$g\Bin\Win64 - Copy\$asi"))
  $g = "$T\ro"; Game $g; Run $In $g; $lock = [IO.File]::Open("$g\Bin\Win64\version.dll", 'Open', 'Read', 'Read'); Run "$Pkg\Uninstall-Windows.bat" $g; $lock.Close()
  Check 'uninstall with a locked loader: says so' ($RC -eq 1 -and $Out -match 'could not delete' -and $Out -notmatch 'Done\.')
  Copy-Item -Recurse $Pkg "$T\100% mods"; $g = "$T\pc"; Game $g; Run "$T\100% mods\Install-Windows.bat" $g; Check 'extracted to a folder with a percent sign' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\$asi"))
  $g = "$T\deep"; Game $g; Run $In $g; New-Item -ItemType Directory "$g\Bin\Win64\plugins\sub" | Out-Null; Set-Content "$g\Bin\Win64\plugins\sub\Other.asi" x; Run "$Pkg\Uninstall-Windows.bat" $g
  Check 'plugin two folders below: loader stays' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\version.dll") -and -not (Test-Path "$g\Bin\Win64\$asi"))
  $g = "$T\in"; Game $g; Copy-Item -Recurse $Pkg "$g\PWR-2.1"; Run "$g\PWR-2.1\Install-Windows.bat"; Check 'extracted into the game folder: this copy' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\$asi"))
  $g = "$T\K$([char]0xF6)nigreich $([char]0x416)"; Game $g; Copy-Item -Recurse $Pkg "$g\PWR"; Push-Location $g; Run 'PWR\Install-Windows.bat'; Check 'folder with other letters: installs' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\$asi"))
  Set-Content "$g\Mods\vortex.deployment.json" '{"files":[{"relPath":"PlanarWaterReflections\\Data\\PlanarWaterReflections.pak"}]}'; Run 'PWR\Install-Windows.bat'; Check '  from Vortex: left as it is' ($RC -eq 0 -and $Out -match 'already in place')
  Run 'PWR\Uninstall-Windows.bat'; Pop-Location; Check '  from Vortex: the uninstaller leaves the files to Vortex' ((Test-Path "$g\Mods\PlanarWaterReflections\Data\PlanarWaterReflections.pak") -and $Out -match 'installed by Vortex')
  $g = "$T\unk"; Game $g 'Bin\SomethingNew'; Run $In $g; Check 'unknown folder name' ($RC -eq 0 -and (Test-Path "$g\Bin\SomethingNew\$asi"))
  foreach ($s in 'Bin', 'Bin\Win64', 'Bin\Win64\KingdomCome.exe') { $g = "$T\d" + $s.Length; Game $g; Run $In "$g\$s"; Check "dragged $s" ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\$asi")) }
  $g = "$T\Kingdom Come- Deliverance"; Game "$g\Content"; Run $In $g; Check 'Xbox folder (Content inside)' ($RC -eq 0 -and (Test-Path "$g\Content\Bin\Win64\$asi"))
  }
  if ($Part -ne 'install') {
  'Search:'
  $Pk2 = "$T\pkg"; Copy-Item -Recurse $Pkg $Pk2; $b = [IO.File]::ReadAllText("$Pk2\Install-Windows.bat")
  $b = $b.Replace('HKCU\Software\Valve\Steam', 'HKCU\Software\PWRInstallTest\Steam').Replace('HKLM\SOFTWARE\WOW6432Node\Valve\Steam', 'HKCU\Software\PWRInstallTest\SteamHKLM').Replace('%ProgramFiles(x86)%', "$T\none").Replace('%ProgramFiles%', "$T\none").Replace('HKLM\SOFTWARE\WOW6432Node\GOG.com\Games', 'HKCU\Software\PWRInstallTest\GOG').Replace('HKLM\SOFTWARE\GOG.com\Games', 'HKCU\Software\PWRInstallTest\GOG2').Replace('%ProgramData%', "$T\pd").Replace('%%D:\%%~X', "$T\%%D\%%~X")
  [IO.File]::WriteAllText("$Pk2\Install-Windows.bat", $b); $In2 = "$Pk2\Install-Windows.bat"
  Run $In2; Check 'nothing installed: asks, then says so' ($RC -eq 1 -and $Out -match 'Where is it installed')
  $g = "$T\Xb"; New-Item -ItemType Directory "$T\E" | Out-Null; Game "$T\E\XboxGames\Kingdom Come- Deliverance\Content"; Run $In2; Check 'Xbox app' ($RC -eq 0 -and (Test-Path "$T\E\XboxGames\Kingdom Come- Deliverance\Content\Bin\Win64\$asi"))
  $g = "$T\Epic Games\KCD, 1 & 2"; Game $g 'Bin\Win64MasterMasterEpicPGO'; $m = "$T\pd\Epic\EpicGamesLauncher\Data\Manifests"; New-Item -ItemType Directory -Force $m | Out-Null
  Set-Content "$m\AA.item" "{`r`n`t`"DisplayName`": `"Other`",`r`n`t`"InstallLocation`": `"C:\\Nope`",`r`n}"
  $g2 = "$T\Epic Games\KingdomComeDeliverance2"; Game $g2 'Bin\Win64MasterMasterEpicPGO'; Set-Content "$m\AB.item" "{`r`n`t`"InstallLocation`": `"$($g2.Replace('\','\\'))`",`r`n}"
  Run $In2 $g2; Check 'Kingdom Come 2 as argument: refuses' ($RC -eq 1 -and -not (Test-Path "$g2\Mods"))
  New-Item -ItemType Directory "$T\leer" | Out-Null; Run $In2 "$T\leer"; Check 'wrong folder as argument: refuses, does not take another copy' ($RC -eq 1 -and $Out -match 'in that folder')
  Set-Content "$m\BB.item" "{`r`n`t`"ManifestLocation`": `"C:\\x`",`r`n`t`"InstallLocation`": `"$($g.Replace('\','\\'))`",`r`n`t`"AppName`": `"Eel`"`r`n}"
  Run $In2; Check 'Epic manifest, comma and & in the path, Kingdom Come 2 next to it' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64MasterMasterEpicPGO\$asi"))
  $g = "$T\GOG Games\Kingdom Come Deliverance"; Game $g; New-Item -Force "$K\GOG\111", "$K\GOG\1719198803" | Out-Null
  New-ItemProperty "$K\GOG\111" path -Value 'C:\Some Game' | Out-Null; New-ItemProperty "$K\GOG\1719198803" path -Value $g | Out-Null; New-ItemProperty "$K\GOG\1719198803" exe -Value "$g\x.exe" | Out-Null
  Run $In2; Check 'GOG registry' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\$asi"))
  $g = "$T\Lib 2\steamapps\common\KingdomComeDeliverance"; Game $g; New-Item -ItemType Directory -Force "$T\Steam\steamapps" | Out-Null; New-Item -Force "$K\Steam" | Out-Null; New-ItemProperty "$K\Steam" SteamPath -Value "$T\Steam".Replace('\', '/') | Out-Null
  Set-Content "$T\Steam\steamapps\libraryfolders.vdf" "`"libraryfolders`"`r`n{`r`n`t`"1`"`r`n`t{`r`n`t`t`"path`"`t`t`"$("$T\Lib 2".Replace('\','\\'))`"`r`n`t}`r`n}"
  Run $In2; Check 'Steam library' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\$asi"))
  Remove-Item "$g\Bin\Win64\$asi"; Remove-Item -Recurse "$K\Steam"; New-Item -Force "$K\SteamHKLM" | Out-Null; New-ItemProperty "$K\SteamHKLM" InstallPath -Value "$T\Steam" | Out-Null
  Run $In2; Check 'Steam library, administrator with another account' ($RC -eq 0 -and (Test-Path "$g\Bin\Win64\$asi"))
  }
} finally { Remove-Item -Recurse -Force $T -ErrorAction SilentlyContinue; Remove-Item -Recurse -Force $K -ErrorAction SilentlyContinue }
"$script:P passed, $script:F failed"
