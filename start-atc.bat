@echo off
setlocal
cd /d "%~dp0"

echo ==================================================
echo   ATC NEXUS - Local Aviation Simulator Launcher
echo ==================================================
echo.

if exist "C:\msys64\ucrt64\bin" set "PATH=C:\msys64\ucrt64\bin;%PATH%"

:: 1. Check Node.js dependency
where node >nul 2>nul
if errorlevel 1 (
    echo [ERROR] Node.js was not found in PATH or C:\msys64\ucrt64\bin.
    echo         Please install Node.js or MSYS2 UCRT64 nodejs and try again.
    pause
    exit /b 1
)

:: 2. Build C++17 backend if binary does not exist
if not exist "backend\build\atc_server.exe" (
    echo [INFO] C++17 backend binary not found. Building with CMake + Ninja...
    where cmake >nul 2>nul
    if errorlevel 1 (
        echo [ERROR] CMake not found. Install CMake + GCC C++17 toolchain first.
        pause
        exit /b 1
    )
    cmake -S backend -B backend\build -G Ninja -DCMAKE_BUILD_TYPE=Release
    if errorlevel 1 (
        echo [ERROR] CMake configure failed.
        pause
        exit /b 1
    )
    cmake --build backend\build
    if errorlevel 1 (
        echo [ERROR] C++17 build failed.
        pause
        exit /b 1
    )
)

:: 3. Install frontend dependencies if missing
if not exist "frontend\node_modules\vite\bin\vite.js" (
    echo [INFO] Installing React frontend dependencies...
    pushd frontend
    call npm install
    popd
    if errorlevel 1 (
        echo [ERROR] npm install failed.
        pause
        exit /b 1
    )
)

if not exist ".atc-pids" mkdir ".atc-pids"
if not exist "data" mkdir "data"

:: 4. Choose first free backend port (tries 8080, 8085, 8088, 9080 to avoid conflicts with apps like iVMS-4200)
set "ATC_PORT="
for %%P in (8080 8085 8088 9080) do (
    if not defined ATC_PORT (
        powershell -NoProfile -ExecutionPolicy Bypass -Command "if (Get-NetTCPConnection -LocalPort %%P -State Listen -ErrorAction SilentlyContinue) { exit 1 } else { exit 0 }"
        if not errorlevel 1 set "ATC_PORT=%%P"
    )
)
if not defined ATC_PORT set "ATC_PORT=8085"
if not "%ATC_PORT%"=="8080" echo [INFO] Port 8080 is in use by another application. Using port %ATC_PORT% instead...
set "PORT=%ATC_PORT%"
set "VITE_API_BASE_URL=http://localhost:%ATC_PORT%"

:: 5. Start C++17 Backend and record its PID
echo [1/3] Starting C++17 REST Backend on http://localhost:%ATC_PORT% ...
powershell -NoProfile -ExecutionPolicy Bypass -Command "$env:PORT='%ATC_PORT%'; $p = Start-Process -FilePath '%cd%\backend\build\atc_server.exe' -WorkingDirectory '%cd%' -WindowStyle Minimized -PassThru; Set-Content -Path '%cd%\.atc-pids\backend.pid' -Value $p.Id"
if errorlevel 1 (
    echo [ERROR] Failed to start backend process.
    pause
    exit /b 1
)

:: 6. Wait for backend health verification
echo [2/3] Waiting for backend health check (/api/health)...
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ok = $false; for ($i=0; $i -lt 20; $i++) { try { $r = Invoke-RestMethod -Uri 'http://127.0.0.1:%ATC_PORT%/api/health' -TimeoutSec 2; if ($r.status -eq 'ok') { $ok = $true; Write-Host ('      Backend healthy (Session: ' + $r.sessionId + ')') -ForegroundColor Green; break } } catch { Start-Sleep -Milliseconds 750 } }; if (-not $ok) { exit 1 }"
if errorlevel 1 (
    echo [ERROR] Backend did not respond to /api/health within timeout.
    echo         Run stop-atc.bat and check port %ATC_PORT% availability.
    pause
    exit /b 1
)

:: 7. Start React + Vite Frontend and record its PID
echo [3/3] Starting React Frontend on http://localhost:5173 ...
powershell -NoProfile -ExecutionPolicy Bypass -Command "$env:VITE_API_BASE_URL='http://localhost:%ATC_PORT%'; $p = Start-Process -FilePath 'node' -ArgumentList './node_modules/vite/bin/vite.js','--port','5173','--host' -WorkingDirectory '%cd%\frontend' -WindowStyle Minimized -PassThru; Set-Content -Path '%cd%\.atc-pids\frontend.pid' -Value $p.Id"
if errorlevel 1 (
    echo [ERROR] Failed to start frontend dev server.
    pause
    exit /b 1
)

powershell -NoProfile -Command "Start-Sleep -Seconds 2"
echo.
echo [READY] Opening ATC Nexus in your default browser...
start "" "http://localhost:5173"
echo.
echo   Frontend : http://localhost:5173
echo   Backend  : http://localhost:%ATC_PORT%/api/health
echo   Database : data\atc_nexus.db (preserved on stop)
echo.
echo   Double-click stop-atc.bat when you want to shut down ATC Nexus.
echo.
endlocal
