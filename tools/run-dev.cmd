@echo off
rem Starts the development build (build\bin\RestaurantManager.exe). Double-click it.
rem
rem A development build has no Qt DLLs beside it, so double-clicking the .exe itself fails with "Qt5Core.dll was
rem not found". This puts Qt on PATH first. It also uses its own data folder, so the restaurant's real data in
rem %APPDATA%\RestaurantManager is never touched; set RESTAURANT_DATA_DIR first to use another folder.

setlocal
set "QT_BIN=C:\Qt\5.12.12\mingw73_64\bin"
set "MINGW_BIN=C:\Qt\Tools\mingw730_64\bin"
set "PROGRAM=%~dp0..\build\bin\RestaurantManager.exe"

if not exist "%QT_BIN%\Qt5Core.dll" (
    echo Qt was not found in %QT_BIN%. See docs\SETUP.md, section 2.
    pause
    exit /b 1
)
if not exist "%PROGRAM%" (
    echo The program hasn't been built yet. See docs\SETUP.md, section 3.
    pause
    exit /b 1
)

set "PATH=%MINGW_BIN%;%QT_BIN%;%PATH%"
if "%RESTAURANT_DATA_DIR%"=="" set "RESTAURANT_DATA_DIR=%USERPROFILE%\Restaurant Manager dev"
if not exist "%RESTAURANT_DATA_DIR%" mkdir "%RESTAURANT_DATA_DIR%"

rem A licence key is for the PC, not the folder: reuse this PC's, so the new folder doesn't ask for one.
if not exist "%RESTAURANT_DATA_DIR%\licence.key" if exist "%APPDATA%\RestaurantManager\licence.key" (
    copy /y "%APPDATA%\RestaurantManager\licence.key" "%RESTAURANT_DATA_DIR%\licence.key" >nul
)

start "" "%PROGRAM%"
