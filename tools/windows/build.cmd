@echo off
setlocal
rem Start from a Visual Studio developer prompt for x64 or ARM64.
if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" goto build
if /i "%VSCMD_ARG_TGT_ARCH%"=="arm64" goto build
echo Use an x64 or ARM64 Visual Studio developer prompt.
exit /b 1
:build
pushd "%~dp0"
set "OUT=..\..\build\win-%VSCMD_ARG_TGT_ARCH%"
if not exist "%OUT%" mkdir "%OUT%"
rc /nologo /fo "%OUT%\setup.res" setup.rc || goto fail
cl /nologo /utf-8 /std:c++17 /EHsc /MT /O2 /W4 /permissive- /D_WIN32_WINNT=0x0A00 /Fo"%OUT%\setup.obj" /Fe"%OUT%\OneOCR-Setup.exe" setup.cpp "%OUT%\setup.res" user32.lib ole32.lib gdi32.lib gdiplus.lib shell32.lib comdlg32.lib bcrypt.lib /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTUAC:"level='asInvoker' uiAccess='false'" || goto fail
popd
exit /b 0
:fail
popd
exit /b 1
