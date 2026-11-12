@echo off
setlocal
set "ROOT=%~dp0"

if not defined QT_DIR (
    echo QT_DIR is not set. Set it to your Qt MSVC kit directory, for example:
    echo   set QT_DIR=C:\Qt\6.12.0\msvc2022_64
    echo Then run this script again.
    exit /b 1
)

cmake -S "%ROOT%." -B "%ROOT%build" -DCMAKE_PREFIX_PATH="%QT_DIR%"
if errorlevel 1 exit /b %errorlevel%

cmake --build "%ROOT%build" --config Release
if errorlevel 1 exit /b %errorlevel%

ctest --test-dir "%ROOT%build" -C Release --output-on-failure
if errorlevel 1 exit /b %errorlevel%

echo.
echo Build finished. Run run_gui.bat to start the application.
endlocal
