@echo off
chcp 65001 > nul
rem Windows에서 터독터독을 빌드함.
rem MSYS2 UCRT64 등의 MinGW g++가 PATH에 있어야 함.
rem 결과: build\terdoc.exe (프로그램), build\terdoc_tests.exe (테스트)

setlocal enabledelayedexpansion
cd /d "%~dp0"
if not exist build mkdir build

set FLAGS=-std=c++17 -O2 -Wall -Wextra -Wpedantic -Isrc -static -s
set LIB=
for %%f in (src\terminal\*.cpp src\text\*.cpp src\input\*.cpp src\edit\*.cpp src\file\*.cpp src\ai\*.cpp) do set LIB=!LIB! %%f
set TESTS=
for %%f in (tests\*.cpp) do set TESTS=!TESTS! %%f

echo 프로그램 빌드 중...
g++ %FLAGS% src\main.cpp %LIB% -o build\terdoc.exe -lshell32
if errorlevel 1 goto failed

echo 테스트 빌드 중...
g++ %FLAGS% %LIB% %TESTS% -o build\terdoc_tests.exe
if errorlevel 1 goto failed

build\terdoc_tests.exe
if errorlevel 1 goto failed
echo 완료: build\terdoc.exe
exit /b 0

:failed
echo 빌드 또는 테스트 실패
exit /b 1
