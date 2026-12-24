@echo off
rem Needs: VS 2022 (C++), CMake, Qt 6 (set QT_DIR), vcpkg (set VCPKG_ROOT)
cd /d "%~dp0.."
if "%QT_DIR%"=="" (echo Set QT_DIR, e.g. C:\Qt\6.7.3\msvc2019_64 & exit /b 1)
if "%VCPKG_ROOT%"=="" (echo Set VCPKG_ROOT to your vcpkg folder & exit /b 1)
"%VCPKG_ROOT%\vcpkg" install sqlite3:x64-windows-static-md || exit /b 1
cmake --preset windows-release || exit /b 1
cmake --build --preset windows-release || exit /b 1
ctest --preset windows-release || exit /b 1
