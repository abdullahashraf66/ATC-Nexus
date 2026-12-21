@echo off
setlocal
cd /d "%~dp0"

echo ============================================================
echo   ATC NEXUS - Complete Automated QA & Verification Pipeline
echo ============================================================
echo.

if exist "C:\msys64\ucrt64\bin" set "PATH=C:\msys64\ucrt64\bin;%PATH%"

set "TEST_API_PORT=8095"
set "TEST_UI_PORT=5174"
set "TEST_DB=data\test_qa_isolated.db"
set "OVERALL_FAIL=0"

:: 1. Build C++17 Backend & Tests
echo [1/5] Building C++17 Backend and Test Suite...
if not exist "backend\build\CMakeCache.txt" (
    cmake -S backend -B backend\build -G Ninja -DCMAKE_BUILD_TYPE=Release
    if errorlevel 1 (
        echo [FAIL] CMake configure failed.
        exit /b 1
    )
)
cmake --build backend\build
if errorlevel 1 (
    echo [FAIL] C++17 build failed.
    exit /b 1
)

:: 2. Run C++ Unit, Regression & Stress Tests (CTest / atc_tests.exe)
echo.
echo [2/5] Running C++17 Unit, Statistics & 150-Aircraft Stress Tests...
backend\build\atc_tests.exe
if errorlevel 1 (
    echo [FAIL] C++17 test suite failed.
    set "OVERALL_FAIL=1"
)

:: 3. Frontend TypeScript Type Check & Production Build
echo.
echo [3/5] Running Frontend TypeScript Check and Vite Production Build...
pushd frontend
node ./node_modules/typescript/bin/tsc --noEmit
if errorlevel 1 (
    echo [FAIL] TypeScript check failed.
    set "OVERALL_FAIL=1"
)
node ./node_modules/vite/bin/vite.js build
if errorlevel 1 (
    echo [FAIL] Vite production build failed.
    set "OVERALL_FAIL=1"
)
popd

:: 4. Start Isolated Backend & Frontend for Integration + Playwright E2E
echo.
echo [4/5] Running Live HTTP API Integration Tests (isolated DB: %TEST_DB%)...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$env:PORT='%TEST_API_PORT%'; $env:ATC_DB_PATH='%TEST_DB%'; $env:ATC_TEST_API_URL='http://127.0.0.1:%TEST_API_PORT%'; " ^
  "$b = Start-Process -FilePath '%cd%\backend\build\atc_server.exe' -WorkingDirectory '%cd%' -PassThru -WindowStyle Hidden; " ^
  "Start-Sleep -Seconds 2; " ^
  "try { node '%cd%\tests\api_integration_test.mjs'; $ec = $LASTEXITCODE } finally { Stop-Process -Id $b.Id -Force -ErrorAction SilentlyContinue; Start-Sleep -Milliseconds 300; Remove-Item '%cd%\data\test_qa_isolated.db*' -Force -ErrorAction SilentlyContinue }; " ^
  "exit $ec"
if errorlevel 1 (
    echo [FAIL] Live HTTP API integration tests failed.
    set "OVERALL_FAIL=1"
)

:: 5. Run Real Browser Playwright E2E UI Tests
echo.
echo [5/5] Running Real Browser Playwright E2E UI Tests...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$env:PORT='%TEST_API_PORT%'; $env:ATC_DB_PATH='%TEST_DB%'; $env:VITE_API_BASE_URL='http://127.0.0.1:%TEST_API_PORT%'; " ^
  "$env:ATC_TEST_API_URL='http://127.0.0.1:%TEST_API_PORT%'; $env:ATC_TEST_FRONTEND_URL='http://127.0.0.1:%TEST_UI_PORT%'; " ^
  "$b = Start-Process -FilePath '%cd%\backend\build\atc_server.exe' -WorkingDirectory '%cd%' -PassThru -WindowStyle Hidden; " ^
  "$f = Start-Process -FilePath 'node' -ArgumentList './node_modules/vite/bin/vite.js','--port','%TEST_UI_PORT%','--host' -WorkingDirectory '%cd%\frontend' -PassThru -WindowStyle Hidden; " ^
  "Start-Sleep -Seconds 3; " ^
  "try { node '%cd%\tests\e2e_playwright_test.mjs'; $ec = $LASTEXITCODE } finally { Stop-Process -Id $f.Id -Force -ErrorAction SilentlyContinue; Stop-Process -Id $b.Id -Force -ErrorAction SilentlyContinue; Start-Sleep -Milliseconds 300; Remove-Item '%cd%\data\test_qa_isolated.db*' -Force -ErrorAction SilentlyContinue }; " ^
  "exit $ec"
if errorlevel 1 (
    echo [FAIL] Playwright browser E2E tests failed.
    set "OVERALL_FAIL=1"
)

echo.
echo ============================================================
if "%OVERALL_FAIL%"=="0" (
    echo   ALL QA PIPELINE STAGES PASSED!
) else (
    echo   ONE OR MORE QA STAGES FAILED. SEE LOG ABOVE.
)
echo ============================================================
endlocal & exit /b %OVERALL_FAIL%
