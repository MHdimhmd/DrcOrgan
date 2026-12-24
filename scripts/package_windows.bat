@echo off
cd /d "%~dp0.."
call scripts\build_windows.bat || exit /b 1
if not exist build\Release\DexOrgan.exe (echo The UI was not built. Check QT_DIR. & exit /b 1)
cmake --install build --config Release --prefix dist\DexOrgan || exit /b 1
"%QT_DIR%\bin\windeployqt" --release --no-translations dist\DexOrgan\DexOrgan.exe || exit /b 1
powershell -NoProfile -Command "Compress-Archive -Path dist\DexOrgan -DestinationPath dist\DexOrgan-win64.zip -Force"
echo Created dist\DexOrgan-win64.zip
