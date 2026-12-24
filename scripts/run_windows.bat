@echo off
cd /d "%~dp0.."
if not exist dist\DexOrgan\DexOrgan.exe call scripts\package_windows.bat || exit /b 1
start "" dist\DexOrgan\DexOrgan.exe
