@echo off
setlocal
set "EXE=%~dp0build\Release\traffic_ca_gui.exe"
if not exist "%EXE%" (
    set "EXE=%~dp0build\Debug\traffic_ca_gui.exe"
)
if not exist "%EXE%" (
    echo traffic_ca_gui.exe was not found. Run build_windows.bat first.
    exit /b 1
)
start "" "%EXE%"
endlocal
