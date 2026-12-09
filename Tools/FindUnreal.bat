@echo off
rem HW_UE may point to a custom installation. Otherwise look in the two usual UE 5.9 locations.
if defined HW_UE goto validate
if exist "%USERPROFILE%\Epic Games\UE_5.9\Engine\Build\BatchFiles\Build.bat" (
    set "HW_UE=%USERPROFILE%\Epic Games\UE_5.9"
) else (
    set "HW_UE=%ProgramFiles%\Epic Games\UE_5.9"
)
:validate
if exist "%HW_UE%\Engine\Build\BatchFiles\Build.bat" exit /b 0
echo Unreal Engine build tools were not found at "%HW_UE%". Set HW_UE to the Unreal Engine 5.9 installation folder. 1>&2
exit /b 1
