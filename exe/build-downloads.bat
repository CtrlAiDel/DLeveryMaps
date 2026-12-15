@echo off
rem Builds the files offered on the website, into ..\Website\downloads:
rem   DLeveryMaps.dll        the plain plugin (built from this repository)
rem   DLeveryMaps_Setup.exe  the installer, with that same DLL inside
rem   DLeveryMaps.zip        the plain plugin, as plugins\DLeveryMaps.dll
rem Needs the Visual Studio 2022 C++ build tools (with CMake) and the BakkesMod SDK.
setlocal
set HERE=%~dp0
for %%i in ("%HERE%..") do set PLUGIN_SRC=%%~fi
for %%i in ("%HERE%..\Website\downloads") do set OUT=%%~fi
set OBJ=%HERE%obj

set VSWHERE="%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`%VSWHERE% -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VS=%%i
if not defined VS ( echo Visual Studio C++ build tools not found & exit /b 1 )
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CMK=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake
set PATH=%CMK%\CMake\bin;%CMK%\Ninja;%PATH%

rem 1. Plugin
cmake -S "%PLUGIN_SRC%" -B "%PLUGIN_SRC%\build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=cl || exit /b 1
cmake --build "%PLUGIN_SRC%\build" || exit /b 1
if not exist "%OUT%" mkdir "%OUT%"
if not exist "%OBJ%" mkdir "%OBJ%"
copy /y "%PLUGIN_SRC%\build\DLeveryMaps.dll" "%OUT%\DLeveryMaps.dll" >nul || exit /b 1

rem 2. Setup (Setup.rc embeds DLeveryMaps.dll from %OUT%)
set FLAGS=/nologo /std:c++17 /O2 /MD /EHsc /utf-8 /W3 /permissive- /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /Fo"%OBJ%\\"
rc /nologo /i "%OUT%" /fo "%OBJ%\Setup.res" "%HERE%Setup.rc" || exit /b 1
cl %FLAGS% "%HERE%Setup.cpp" "%OBJ%\Setup.res" /Fe"%OUT%\DLeveryMaps_Setup.exe" /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib ole32.lib comctl32.lib advapi32.lib || exit /b 1

rem 3. Zip of the plain plugin, as plugins\DLeveryMaps.dll (the layout modifyapp.com expects)
set ZIPDIR=%OBJ%\zip
if exist "%ZIPDIR%" rmdir /s /q "%ZIPDIR%"
mkdir "%ZIPDIR%\plugins" || exit /b 1
copy /y "%OUT%\DLeveryMaps.dll" "%ZIPDIR%\plugins\DLeveryMaps.dll" >nul || exit /b 1
if exist "%OUT%\DLeveryMaps.zip" del /q "%OUT%\DLeveryMaps.zip"
"%SystemRoot%\System32\tar.exe" -a -c -f "%OUT%\DLeveryMaps.zip" -C "%ZIPDIR%" plugins || exit /b 1

echo.
echo Built in %OUT%: DLeveryMaps.dll, DLeveryMaps_Setup.exe, DLeveryMaps.zip
