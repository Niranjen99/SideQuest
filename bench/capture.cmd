@echo off
rem Records one 60-second frame-time capture of Genshin Impact with PresentMon.
rem Run from an ADMINISTRATOR Command Prompt (Genshin runs elevated, so reading its frame events
rem needs admin too):
rem
rem     cd /d D:\Projects\SideQuest
rem     bench\capture.cmd A1
rem
rem The label names the scenario and run (A1, B1, C1, D1, A2, ...). Output: bench\results\<label>.csv
rem You have 5 seconds after pressing Enter to click back into the game before recording starts.

if "%~1"=="" (
  echo Usage: bench\capture.cmd ^<label^>    for example  bench\capture.cmd A1
  exit /b 1
)
set PRESENTMON=%~dp0PresentMon-2.6.1-x64.exe
if not exist "%PRESENTMON%" (
  echo PresentMon not found: %PRESENTMON%
  exit /b 1
)
if not exist "%~dp0results" mkdir "%~dp0results"

"%PRESENTMON%" --process_name GenshinImpact.exe --output_file "%~dp0results\%~1.csv" --delay 5 --timed 60 --terminate_after_timed --no_console_stats
echo Saved %~dp0results\%~1.csv
