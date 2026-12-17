@echo off
rem Makes ..\Website\maps.json. Double-click it, then upload that file to the website.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0update-list.ps1" %*
set RESULT=%ERRORLEVEL%
if not defined DLM_NOPAUSE pause
exit /b %RESULT%
