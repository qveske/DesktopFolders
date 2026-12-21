@echo off
cd /d "%~dp0"
if not exist portable.flag exit /b 1
if not exist Data exit /b 1
echo Close Desktop Folders first. Restore desktop items in all Portable profiles?
choice /C YN
if errorlevel 2 exit /b
start "" /wait "%~dp0DesktopFolders.exe" --release-all
if errorlevel 1 (echo Check DesktopFolders-Recovery.exe before removing Portable.) else (echo Done. Verify your desktop before deleting Data.)
pause
