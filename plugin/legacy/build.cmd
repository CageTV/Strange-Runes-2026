@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set VCPKG_ROOT=C:\vcpkg
cd /d "%~dp0"
if not exist build\release\CMakeCache.txt cmake --preset release || exit /b 1
cmake --build --preset release || exit /b 1
