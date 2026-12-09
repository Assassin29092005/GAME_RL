@echo off
rem Hellwalker - build the editor target (close the editor first: new UPROPERTY/UFUNCTION need a full rebuild, PLAN §7).
rem Extra arguments pass to UBT: -NoHotReloadFromIDE builds while ANOTHER project's editor (same engine) has Live Coding on.
setlocal
call "%~dp0FindUnreal.bat" || exit /b 1
set "UE=%HW_UE%"
call "%UE%\Engine\Build\BatchFiles\Build.bat" HellwalkerRLEditor Win64 Development -Project="%~dp0..\HellwalkerRL.uproject" -WaitMutex %*
exit /b %ERRORLEVEL%
