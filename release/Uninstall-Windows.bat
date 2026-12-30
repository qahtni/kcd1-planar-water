@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem Planar Water Reflections @VERSION@ - uninstaller for Windows (Steam, GOG, Epic, Xbox app).
rem Works from the game folder (the installer leaves a copy there as PlanarWaterReflections-Uninstall.bat),
rem from Mods\PlanarWaterReflections, or from the extracted archive anywhere else (it then finds the game
rem the same way the installer does; or drag the game folder onto this file).
rem What it does:
rem   1. Deletes PlanarWaterReflections.asi, its settings and its log next to KingdomCome.exe.
rem   2. Deletes version.dll and dinput8.dll there if they are the loader this mod installs and no
rem      other .asi plugin is left (another plugin would still need them).
rem   3. Deletes the mod folder and its line in Mods\mod_order.txt
rem      (skipped for a Vortex-installed copy: remove that one in Vortex).
rem   4. Deletes PlanarWaterReflections-Uninstall.bat from the game folder.
rem Files are recognised by their exact size in bytes.
title Planar Water Reflections - uninstall
set "UAL_SIZE=@UAL_SIZE@"
set "SELF=%~dp0"
set "SELF=%SELF:~0,-1%"
set "ARG=%~1"
set "SELFDEL="
set "LEFT="
echo Planar Water Reflections @VERSION@ - uninstall
rem the copy in the game folder works on that game only, never on another copy
if not defined ARG if /i "%~n0"=="PlanarWaterReflections-Uninstall" set "ARG=%SELF%"
call :findgame
if not defined GAME if not defined ARG call :askgame
if not defined GAME goto :nogame
echo Game folder: "%GAME%"
set "MODS=%GAME%\Mods"
for %%I in ("%B%") do set "BN=Bin\%%~nxI"
tasklist /fi "imagename eq KingdomCome.exe" 2>nul | find /i "KingdomCome.exe" >nul && goto :running

rem 1. The plugin and its loader
:plugin
del /q "%B%\PlanarWaterReflections.asi" "%B%\PlanarWaterReflections.log" "%B%\PlanarWaterReflections.ini" 2>nul
if exist "%B%\PlanarWaterReflections.asi" (set "ERR=Could not delete %BN%\PlanarWaterReflections.asi. Try right-click, Run as administrator." & goto :fail)
echo Plugin: %BN%\PlanarWaterReflections.asi removed.
set "OTHER="
if exist "%B%\*.asi" set "OTHER=1"
rem the loader also looks in these folders and in every folder inside them
for %%D in (scripts plugins update) do dir /s /b /a-d "%B%\%%D\*.asi" >nul 2>nul && set "OTHER=1"
if defined OTHER (echo Loader: another .asi plugin is still in %BN%. The loader is left in place for it.& goto :mods)
call :unload dinput8.dll
call :unload version.dll
if not exist "%B%\version.dll" if not exist "%B%\dinput8.dll" del /q "%B%\Ultimate-ASI-Loader-LICENSE.txt" 2>nul

rem 2. The mod folder
:mods
set "VORTEX="
rem read with "<": findstr itself cannot open a file in a folder with letters like u-umlaut, and a pipe would read percent signs again
for %%V in ("%MODS%\vortex.deployment*.json") do findstr /i /l /c:"PlanarWaterReflections.pak" < "%%~V" >nul 2>nul && set "VORTEX=1"
for /d %%D in ("%MODS%\*") do if exist "%%~fD\Data\PlanarWaterReflections.pak" (set "P=%%~fD" & call :removemod)
if defined LEFT (set "ERR=Not everything could be deleted, see above. Close programs that use the game folder, or try right-click, Run as administrator." & goto :fail)
if /i not "%SELF%"=="%GAME%" del /q "%GAME%\PlanarWaterReflections-Uninstall.bat" 2>nul
echo.
echo Done. The game is back to its original water.
echo.
pause
if defined SELFDEL goto :delmodfolder
if defined SELFKEEP goto :delself
if /i "%SELF%"=="%GAME%" goto :delself
exit /b 0

:unload
if not exist "%B%\%~1" exit /b
for %%I in ("%B%\%~1") do set "CUR=%%~zI"
if not "%CUR%"=="%UAL_SIZE%" (echo Loader: %BN%\%~1 is not the file this mod installs. Left alone.& exit /b)
del /q "%B%\%~1" 2>nul
if exist "%B%\%~1" (set "LEFT=1" & echo Loader: could not delete %BN%\%~1.& exit /b)
echo Loader: %BN%\%~1 removed.
exit /b

rem the path comes in P: "call" would read percent signs in it a second time
:removemod
set "D=%P%"
for %%I in ("%P%") do set "N=%%~nxI"
if defined VORTEX (echo "Mods\%N%" was installed by Vortex: remove the mod in Vortex now.& exit /b)
rem only this mod's own files: a merged mod folder may hold other things
for %%F in (mod.manifest README.txt) do if exist "%D%\%%F" findstr /i /l /c:"Planar Water Reflections" < "%D%\%%F" >nul 2>nul && del /q "%D%\%%F" 2>nul
del /q "%D%\Data\PlanarWaterReflections.pak" "%D%\Install-Windows.bat" "%D%\Install-Linux-SteamDeck.sh" "%D%\Uninstall-Linux-SteamDeck.sh" 2>nul
for %%F in (PlanarWaterReflections.asi PlanarWaterReflections.ini version.dll THIRD_PARTY.txt Ultimate-ASI-Loader-LICENSE.txt) do del /q "%D%\install\%%F" 2>nul
if exist "%D%\Data\PlanarWaterReflections.pak" (set "LEFT=1" & echo Could not delete "Mods\%N%".& exit /b)
rmdir "%D%\Data" 2>nul
rmdir "%D%\install" 2>nul
if /i not "%D%"=="%SELF%" goto :notself
set "SELFDEL=1"
rem the line in mod_order.txt stays when the folder holds other things
set "OTHERS="
for /d %%X in ("%D%\*") do set "OTHERS=1"
for %%X in ("%D%\*") do if /i not "%%~nxX"=="Uninstall-Windows.bat" set "OTHERS=1"
if defined OTHERS (set "SELFDEL=" & set "SELFKEEP=1" & echo "Mods\%N%": this mod's files deleted. The folder stays, it holds other files.& exit /b)
echo "Mods\%N%": this mod's files deleted, the rest follows after you press a key.
goto :unlist
:notself
del /q "%D%\Uninstall-Windows.bat" 2>nul
rmdir "%D%" 2>nul
if exist "%D%\" (echo "Mods\%N%": this mod's files deleted. The folder stays, it holds other files.& exit /b)
echo Deleted "Mods\%N%".
:unlist
if not exist "%MODS%\mod_order.txt" exit /b
type "%MODS%\mod_order.txt" >nul 2>nul || (echo mod_order.txt: could not be read. Take the line "%N%" out by hand.& exit /b)
> "%MODS%\mod_order.txt.pwr-tmp" (for /f "usebackq eol=| delims=" %%L in ("%MODS%\mod_order.txt") do if /i not "%%L"=="%N%" echo.%%L)
move /y "%MODS%\mod_order.txt.pwr-tmp" "%MODS%\mod_order.txt" >nul && echo mod_order.txt: removed "%N%".
exit /b

:delmodfolder
(goto) 2>nul & cd /d "%GAME%" & del /q "%~f0" & rmdir "%SELF%"
:delself
(goto) 2>nul & del /q "%~f0"

:nogame
set "ERR=No Kingdom Come: Deliverance in that folder. It is the folder that holds Bin, Data and Engine."
goto :fail
:running
set "ERR=The game is running. Close it first."
:fail
echo.
setlocal EnableDelayedExpansion
echo ERROR: !ERR!
endlocal
echo.
pause
exit /b 1


@FINDGAME@
