@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem Planar Water Reflections @VERSION@ - installer for Windows (Steam, GOG, Epic, Xbox app).
rem Double-click it in the extracted archive, wherever that is (Downloads, Mods\PlanarWaterReflections, ...).
rem It finds the game itself: in the folder around it (Mods\<mod>), else in every Steam library, else
rem where GOG, Epic or the Xbox app installed it. If it finds nothing it asks. To pick a folder
rem yourself, drag the game folder onto this file.
rem What it does (nothing else):
rem   1. Checks the game is closed.
rem   2. Copies the mod to Mods\PlanarWaterReflections (unless it is already there, e.g. from Vortex).
rem   3. Adds the mod to Mods\mod_order.txt if that file exists and does not list it yet.
rem   4. Copies install\PlanarWaterReflections.asi (the plugin) and install\version.dll (Ultimate ASI
rem      Loader) next to KingdomCome.exe, and PlanarWaterReflections.ini if there is none yet. The loader goes in twice, as version.dll and as dinput8.dll:
rem      on some PCs another program loads the Windows version.dll first and ours is skipped.
rem      A different version.dll or dinput8.dll that is already there is left alone.
rem   5. Copies the uninstaller to the game folder as PlanarWaterReflections-Uninstall.bat.
rem Files are recognised by their exact size in bytes.
title Planar Water Reflections - install
set "ASI_SIZE=@ASI_SIZE@"
set "UAL_SIZE=@UAL_SIZE@"
set "SELF=%~dp0"
set "SELF=%SELF:~0,-1%"
set "ARG=%~1"
set "COPIED="
echo Planar Water Reflections @VERSION@ - install
call :findgame
if not defined GAME if not defined ARG call :askgame
if not defined GAME goto :nogame
if /i "%SELF%"=="%GAME%" (set "ERR=Extract the archive into a folder of its own, for example Downloads, not into the game folder itself." & goto :fail)
echo Game folder: "%GAME%"
set "MODS=%GAME%\Mods"
for %%I in ("%B%") do set "BN=Bin\%%~nxI"
tasklist /fi "imagename eq KingdomCome.exe" 2>nul | find /i "KingdomCome.exe" >nul && goto :running
if not exist "%SELF%\Data\PlanarWaterReflections.pak" (set "ERR=Data\PlanarWaterReflections.pak is missing from the extracted folder." & goto :fail)
if not exist "%SELF%\install\PlanarWaterReflections.asi" (set "ERR=install\PlanarWaterReflections.asi is missing from the extracted folder." & goto :fail)
if not exist "%SELF%\install\PlanarWaterReflections.ini" (set "ERR=install\PlanarWaterReflections.ini is missing from the extracted folder." & goto :fail)
if not exist "%SELF%\install\version.dll" (set "ERR=install\version.dll is missing from the extracted folder." & goto :fail)
rem (no "call" with SELF in it: call reads percent signs a second time)
for %%I in ("%SELF%\install\PlanarWaterReflections.asi") do set "SZ=%%~zI"
if not "%SZ%"=="%ASI_SIZE%" (set "ERR=install\PlanarWaterReflections.asi is damaged. Download the mod again." & goto :fail)
for %%I in ("%SELF%\install\version.dll") do set "SZ=%%~zI"
if not "%SZ%"=="%UAL_SIZE%" (set "ERR=install\version.dll is damaged. Download the mod again." & goto :fail)

rem 1. Mod files
set "MODDIR=" & set "INMODS=" & set "OTHER="
for %%I in ("%SELF%\..") do if /i "%%~fI"=="%MODS%" set "MODDIR=%SELF%"
if defined MODDIR set "INMODS=1"
for /d %%D in ("%MODS%\*") do if exist "%%~fD\Data\PlanarWaterReflections.pak" (set "P=%%~fD" & call :modcopy)
if not defined OTHER goto :onecopy
set "ERR=There is another copy of this mod in Mods\%OTHER%. Delete that folder (or remove it in Vortex), then run this again."
goto :fail
:onecopy
if defined INMODS goto :modready
rem read with "<": findstr itself cannot open a file in a folder with letters like u-umlaut, and a pipe would read percent signs again
if defined MODDIR for %%V in ("%MODS%\vortex.deployment*.json") do findstr /i /l /c:"PlanarWaterReflections.pak" < "%%~V" >nul 2>nul && goto :modready
if not defined MODDIR set "MODDIR=%MODS%\PlanarWaterReflections"
if not exist "%MODDIR%\Data" mkdir "%MODDIR%\Data" 2>nul
rem a merged mod folder has a manifest and a readme of its own: they stay
if exist "%MODDIR%\mod.manifest" (findstr /i /l /c:"Planar Water Reflections" < "%MODDIR%\mod.manifest" >nul 2>nul || goto :manifestdone)
del /f /q "%MODDIR%\mod.manifest" 2>nul
copy /y "%SELF%\mod.manifest" "%MODDIR%\mod.manifest" >nul || goto :copyfail
:manifestdone
rem del first: a file that is a link into another folder must not change the file there
del /f /q "%MODDIR%\Data\PlanarWaterReflections.pak" 2>nul
copy /y "%SELF%\Data\PlanarWaterReflections.pak" "%MODDIR%\Data\PlanarWaterReflections.pak" >nul || goto :copyfail
if exist "%MODDIR%\README.txt" (findstr /i /l /c:"Planar Water Reflections" < "%MODDIR%\README.txt" >nul 2>nul || goto :readmedone)
del /f /q "%MODDIR%\README.txt" 2>nul
copy /y "%SELF%\README.txt" "%MODDIR%\README.txt" >nul
:readmedone
set "COPIED=1"
:modready
for %%I in ("%MODDIR%") do set "NAME=%%~nxI"
if defined COPIED (echo Mod files: copied to "Mods\%NAME%".) else echo Mod files: "Mods\%NAME%" already in place.

rem 2. mod_order.txt (when it exists, the game loads only the mods listed in it)
set "MO=%MODS%\mod_order.txt"
if not exist "%MO%" (echo mod_order.txt: not present, nothing to add.& goto :plugin)
set "LISTED="
for /f "usebackq eol=| delims=" %%L in ("%MO%") do if /i "%%L"=="%NAME%" set "LISTED=1"
if defined LISTED (echo mod_order.txt: already lists the mod.& goto :plugin)
rem without this a file that cannot be read would be replaced by an empty one
type "%MO%" >nul 2>nul || (set "ERR=Could not read Mods\mod_order.txt. Close programs that use it, then run this again." & goto :fail)
> "%MO%.pwr-tmp" (for /f "usebackq eol=| delims=" %%L in ("%MO%") do echo.%%L)
rem through a for variable: a folder name with an ampersand would be run as a command
for %%N in ("%NAME%") do >> "%MO%.pwr-tmp" echo.%%~N
move /y "%MO%.pwr-tmp" "%MO%" >nul || (set "ERR=Could not add the mod to Mods\mod_order.txt." & goto :fail)
echo mod_order.txt: added "%NAME%".

rem 3. The plugin and its loader
:plugin
del /f /q "%B%\PlanarWaterReflections.asi" 2>nul
copy /y /b "%SELF%\install\PlanarWaterReflections.asi" "%B%\PlanarWaterReflections.asi" >nul || goto :copyfail
del /q "%B%\PlanarWaterReflections.log" 2>nul
if not exist "%B%\PlanarWaterReflections.ini" copy /y /b "%SELF%\install\PlanarWaterReflections.ini" "%B%\PlanarWaterReflections.ini" >nul || goto :copyfail
echo Plugin: %BN%\PlanarWaterReflections.asi copied.
call :loader dinput8.dll
call :loader version.dll
if defined LOADERR goto :copyfail
del /f /q "%B%\Ultimate-ASI-Loader-LICENSE.txt" 2>nul
copy /y "%SELF%\install\Ultimate-ASI-Loader-LICENSE.txt" "%B%\Ultimate-ASI-Loader-LICENSE.txt" >nul 2>nul

:uninstaller
del /f /q "%GAME%\PlanarWaterReflections-Uninstall.bat" 2>nul
copy /y "%SELF%\Uninstall-Windows.bat" "%GAME%\PlanarWaterReflections-Uninstall.bat" >nul && echo Uninstaller copied to the game folder: PlanarWaterReflections-Uninstall.bat
echo.
echo Done. Start the game; the first start builds the new water shader once.
echo To check: %BN%\PlanarWaterReflections.log then says "hooks installed".
echo.
pause
exit /b 0

:loader
set "CUR="
if exist "%B%\%~1" for %%I in ("%B%\%~1") do set "CUR=%%~zI"
if defined CUR if not "%CUR%"=="%UAL_SIZE%" (echo Loader: %BN%\%~1 is already there and is a different file. Left alone.& exit /b)
del /f /q "%B%\%~1" 2>nul
copy /y /b "%SELF%\install\version.dll" "%B%\%~1" >nul || (set "LOADERR=1" & exit /b)
echo Loader: %BN%\%~1 copied (Ultimate ASI Loader).
exit /b

:copyfail
set "ERR=Could not copy into the game folder (no permission?). Try right-click, Run as administrator. Xbox app: the game folder must be open for changes (right-click the game, Manage, Files)."
goto :fail
rem the path comes in P: "call" would read percent signs in it a second time
:modcopy
if not defined MODDIR (set "MODDIR=%P%" & exit /b)
if /i not "%P%"=="%MODDIR%" for %%I in ("%P%") do set "OTHER=%%~nxI"
exit /b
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
echo Nothing more was changed.
echo.
pause
exit /b 1


@FINDGAME@
