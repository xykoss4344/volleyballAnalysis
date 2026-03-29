@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64
cd /d "%~dp0"
cmake -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
if %errorlevel% neq 0 ( echo CMAKE CONFIGURE FAILED & exit /b 1 )
cmake --build build --config Release
if %errorlevel% neq 0 ( echo BUILD FAILED & exit /b 1 )
echo.
echo BUILD SUCCEEDED
