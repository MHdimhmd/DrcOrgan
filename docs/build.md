# Build
Requirements: Visual Studio 2022 with C++, CMake 3.21+, Qt 6.4+ (MSVC x64), vcpkg.

    set QT_DIR=C:\Qt\6.7.3\msvc2019_64
    set VCPKG_ROOT=C:\vcpkg
    scripts\package_windows.bat

Output: `dist\DexOrgan\` (EXE plus Qt DLLs, it is not a single file) and `dist\DexOrgan-win64.zip`.
Check on a clean Windows machine that no DLL is missing before distributing.

Core tests only (any OS): `cmake -S . -B build -DDEXORGAN_BUILD_UI=OFF && cmake --build build && ctest --test-dir build`
