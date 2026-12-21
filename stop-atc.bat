@echo off
setlocal
cd /d "%~dp0"

echo ==================================================
echo   ATC NEXUS - Stopping Local Simulator Processes
echo ==================================================
echo.

if not exist ".atc-pids" (
    echo [INFO] No launcher PID files found in .atc-pids\. Nothing to stop.
    goto :done
)

if exist ".atc-pids\frontend.pid" (
    for /f "usebackq delims=" %%P in (".atc-pids\frontend.pid") do (
        echo Stopping ATC Nexus Frontend PID %%P...
        powershell -NoProfile -ExecutionPolicy Bypass -Command "Stop-Process -Id %%P -Force -ErrorAction SilentlyContinue"
    )
    del /f /q ".atc-pids\frontend.pid" >nul 2>nul
)

if exist ".atc-pids\backend.pid" (
    for /f "usebackq delims=" %%P in (".atc-pids\backend.pid") do (
        echo Stopping ATC Nexus C++17 Backend PID %%P...
        powershell -NoProfile -ExecutionPolicy Bypass -Command "Stop-Process -Id %%P -Force -ErrorAction SilentlyContinue"
    )
    del /f /q ".atc-pids\backend.pid" >nul 2>nul
)

rmdir /q ".atc-pids" >nul 2>nul

:done
echo.
echo [OK] ATC Nexus launcher processes stopped.
echo [OK] SQLite historical records in data\atc_nexus.db were NOT deleted.
echo.
endlocal
