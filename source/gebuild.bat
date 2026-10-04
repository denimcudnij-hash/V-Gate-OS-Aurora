@echo off
setlocal
if not exist "%~dp0build" mkdir "%~dp0build"
nasm -f bin "%~dp0programs\GE.ASM" -o "%~dp0build\GE.VGE"
if errorlevel 1 exit /b %errorlevel%
echo Genesis GE built: build\GE.VGE
