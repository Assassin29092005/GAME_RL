@echo off
rem DittoAI - run the shared core and Unreal automation tests headless.
setlocal
call "%~dp0FindUnreal.bat" || exit /b 1
set "UE=%HW_UE%"
"%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0..\HellwalkerRL.uproject" ^
    -ExecCmds="Automation RunTests Project.HellwalkerRL" -TestExit="Automation Test Queue Empty" ^
    -unattended -nullrhi -nosplash -nosound -nopause -HWNoTelemetry -HWNoSave ^
    -ReportExportPath="%~dp0..\Saved\Automation" -abslog="%~dp0..\Saved\Logs\DittoAI-Automation.log"
set RC=%ERRORLEVEL%
findstr /C:"Test Completed" "%~dp0..\Saved\Logs\DittoAI-Automation.log"
echo Exit code %RC% (0 = all passed)
exit /b %RC%
