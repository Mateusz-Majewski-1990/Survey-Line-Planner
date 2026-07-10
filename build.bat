@echo off
setlocal EnableExtensions

cd /d "%~dp0"

echo ============================================
echo  Survey Line Planner - Build
echo ============================================
echo.

where cmake >nul 2>&1
if errorlevel 1 (
    echo ERROR: cmake not found in PATH.
    pause
    exit /b 1
)

where g++ >nul 2>&1
if errorlevel 1 (
    echo ERROR: g++ not found in PATH. Install MinGW/WinLibs.
    pause
    exit /b 1
)

if not exist build mkdir build
pushd build

echo Configuring...
cmake .. -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 (
    echo.
    echo ERROR: CMake configure failed.
    popd
    pause
    exit /b 1
)

echo.
echo Building...
cmake --build . --parallel
if errorlevel 1 (
    echo.
    echo ERROR: Build failed.
    popd
    pause
    exit /b 1
)

popd

if exist "SurveyLinePlanner.exe" (
    copy /Y "build\SurveyLinePlanner.exe" "SurveyLinePlanner.exe" >nul 2>&1
    if errorlevel 1 (
        copy /Y "build\SurveyLinePlanner.exe" "SurveyLinePlanner_new.exe" >nul
        echo NOTE: Old exe was locked. Run SurveyLinePlanner_new.exe
    ) else (
        echo SUCCESS: SurveyLinePlanner.exe
    )
) else (
    copy /Y "build\SurveyLinePlanner.exe" "SurveyLinePlanner.exe" >nul
    echo SUCCESS: SurveyLinePlanner.exe
)

echo.
pause
endlocal
