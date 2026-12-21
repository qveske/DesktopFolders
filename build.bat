@echo off
setlocal
cd /d "%~dp0"
set "CXX="
where x86_64-w64-mingw32-g++ >nul 2>nul && set "CXX=x86_64-w64-mingw32-g++"
if not defined CXX where g++ >nul 2>nul && set "CXX=g++"
if not defined CXX (
  echo MinGW-w64 g++ was not found in PATH.
  echo Install MSYS2 MinGW-w64 GCC and add C:\msys64\mingw64\bin to PATH.
  pause
  exit /b 1
)
where windres >nul 2>nul || (
  echo windres was not found in PATH.
  echo Add the MinGW-w64 bin directory to PATH.
  pause
  exit /b 1
)
echo Using compiler: %CXX%
windres app.rc -O coff -o app.o
if errorlevel 1 (
  echo Resource compilation failed.
  pause
  exit /b 1
)
%CXX% -std=c++17 -Os -s -static -municode -mwindows -DUNICODE -D_UNICODE src/main.cpp app.o -o DesktopFolders.exe -lgdiplus -lshell32 -lole32 -lcomdlg32 -lcomctl32 -luuid -lgdi32 -ladvapi32 -ldwmapi -luxtheme -lwinhttp -lurlmon
if errorlevel 1 (
  echo Build failed.
  pause
  exit /b 1
)
echo.
%CXX% -std=c++17 -Os -s -static -municode -mwindows -DUNICODE -D_UNICODE src/recovery.cpp app.o -o DesktopFolders-Recovery.exe -lshell32
if errorlevel 1 exit /b 1
echo Build complete: %~dp0DesktopFolders.exe
pause
