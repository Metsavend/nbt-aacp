@echo off
rem Automated HUD diagnostic & visual demo from PC over ENET cable (nothing permanently installed on head unit).
rem Uses local\password.txt automatically and writes full copy-pasteable output to hud-test-output.txt.
rem   hud-test.cmd                                  runs: 1) --scan  2) 6WA+0x07/0x08 HUD demo (20s)  3) F15 HUD demo (15s)
rem   hud-test.cmd --rgb                            runs 24s full-RGB 286x150 modern HUD demo on 0x15/0x16 (Day + Night)
rem   hud-test.cmd --scan                           runs only HUD ID scan (0x01..0x40)
rem   hud-test.cmd --layout hud-f11 --demo --seconds 30
setlocal
cd /d "%~dp0"
python scripts\hud_test_remote.py %*
echo.
if exist hud-test-output.txt echo Log file ready to copy: %CD%\hud-test-output.txt
pause
endlocal
