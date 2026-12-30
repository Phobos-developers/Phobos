@echo off
setlocal
chcp 65001 >nul
cd /D "%~dp0"

echo [1/2] Initializing MSVC x86 toolchain...
call "%~dp0run_vsdevcmd.bat" -host_arch=x64 -arch=x86 >nul
if errorlevel 1 (
    echo [ERROR] Failed to initialize Visual Studio Developer Command Prompt.
    if /I not "%~1"=="--no-pause" pause
    exit /b 1
)

cd /D "%~dp0.."
if not exist "build\Tests" mkdir "build\Tests"

echo [2/2] Compiling and running SkillLogicTests...
cl /nologo /std:c++20 /utf-8 /EHsc /W4 /Od /Zi /I"src" /Fo"build\Tests\SkillLogicTests.obj" /Fd"build\Tests\SkillLogicTests.pdb" /Fe"build\Tests\SkillLogicTests.exe" "tests\SkillLogicTests.cpp"
set "BUILD_ERR=%ERRORLEVEL%"
if not "%BUILD_ERR%"=="0" (
    echo [ERROR] Unit test compilation failed with code %BUILD_ERR%.
    if /I not "%~1"=="--no-pause" pause
    exit /b %BUILD_ERR%
)

echo.
"build\Tests\SkillLogicTests.exe"
set "TEST_ERR=%ERRORLEVEL%"
echo.
if /I not "%~1"=="--no-pause" pause
exit /b %TEST_ERR%
