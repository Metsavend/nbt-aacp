@echo off
rem Creates the cross-platform Python installer .zip (for Linux / macOS / Windows)
rem and a clean source .zip inside installer\dist\ ready to upload to GitHub Releases.
setlocal
cd /d "%~dp0"
python scripts\make_release_zip.py
echo.
pause
endlocal
