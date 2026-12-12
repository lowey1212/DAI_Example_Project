@echo off
setlocal EnableExtensions EnableDelayedExpansion

pushd "%~dp0"

REM ===================================================
REM  NOTE FOR FIRST-TIME USERS:
REM  ---------------------------------
REM  If you get an error like:
REM  "running scripts is disabled on this system"
REM  you need to enable PowerShell script execution.
REM
REM  Copy and paste this command into PowerShell:
REM      Set-ExecutionPolicy -Scope CurrentUser -ExecutionPolicy RemoteSigned
REM  Then press Y and Enter.
REM ===================================================

REM This script is intentionally per-plugin.
REM It cleans generated folders below Plugins, builds each plugin in isolation,
REM and copies the rebuilt Binaries back into the source plugin folder so the
REM editor can load the module immediately after the script finishes.

set "UE_ROOT=F:\UE_5_Versions\UE_5.8"
set "RUNUAT=%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat"
set "PROJECT_ROOT=%CD%"
set "PROJECT_FILE="
for %%U in ("%PROJECT_ROOT%\*.uproject") do if not defined PROJECT_FILE set "PROJECT_FILE=%%~fU"
set "PLUGIN_ROOT=%PROJECT_ROOT%\Plugins"
set "PACKAGE_ROOT=%PROJECT_ROOT%\Saved\PluginBuilds"
set "PROJECT_CLEAN_SCRIPT=%PROJECT_ROOT%\CleanAndRegenerate.bat"

if not exist "%RUNUAT%" goto missing_engine
if not exist "%PROJECT_FILE%" goto missing_project
if not exist "%PLUGIN_ROOT%" goto missing_plugins
if not exist "%PROJECT_CLEAN_SCRIPT%" goto missing_clean_script

echo Cleaning and regenerating the project...
call "%PROJECT_CLEAN_SCRIPT%"
if errorlevel 1 goto fail

if not exist "%PACKAGE_ROOT%" mkdir "%PACKAGE_ROOT%"

echo Cleaning generated folders below %PLUGIN_ROOT%...
for /D /R "%PLUGIN_ROOT%" %%G in (Binaries Intermediate Saved) do (
	if exist "%%~fG" (
		echo Removing "%%~fG"
		rmdir /s /q "%%~fG"
	)
)

REM Discover every plugin descriptor below Plugins, including nested plugin folders.
REM This keeps the script in sync when plugins are added or renamed.
set "FOUND_PLUGINS="
for /R "%PLUGIN_ROOT%" %%P in (*.uplugin) do (
	set "FOUND_PLUGINS=1"
	call :BuildPluginOne "%%~fP" || goto fail
)

if not defined FOUND_PLUGINS goto no_plugins

echo.
echo All plugins processed successfully.
goto end

:BuildPluginOne
set "PLUGIN_FILE=%~1"
set "PLUGIN_NAME="
set "PLUGIN_DIR="

if not exist "%PLUGIN_FILE%" (
	echo WARNING: Skipping missing plugin descriptor "%PLUGIN_FILE%".
	exit /b 0
)

for %%P in ("%PLUGIN_FILE%") do (
	set "PLUGIN_NAME=%%~nP"
	set "PLUGIN_DIR=%%~dpP"
)

if not defined PLUGIN_NAME exit /b 0

REM Skip accidental non-plugin metadata if it ever appears.
if /I "%PLUGIN_NAME%"=="README" exit /b 0
if /I "%PLUGIN_NAME%"=="STATUS" exit /b 0
if /I "%PLUGIN_NAME%"=="PLUGIN_OVERVIEW" exit /b 0

echo.
echo ==================================================
echo Processing plugin: %PLUGIN_NAME%
echo Source: %PLUGIN_FILE%
echo ==================================================

set "PLUGIN_PACKAGE=%PACKAGE_ROOT%\%PLUGIN_NAME%"
if exist "%PLUGIN_PACKAGE%" rmdir /s /q "%PLUGIN_PACKAGE%"

echo Building plugin in isolation...
call "%RUNUAT%" BuildPlugin -Plugin="%PLUGIN_FILE%" -Package="%PLUGIN_PACKAGE%" -TargetPlatforms=Win64 -Rocket
if errorlevel 1 exit /b 1

set "PACKED_PLUGIN_DIR=%PLUGIN_PACKAGE%"
if not exist "%PACKED_PLUGIN_DIR%\Binaries" (
	echo ERROR: Built plugin binaries were not found at "%PACKED_PLUGIN_DIR%\Binaries".
	exit /b 1
)

echo Restoring built binaries back to source plugin folder...
if exist "%PLUGIN_DIR%Binaries" rmdir /s /q "%PLUGIN_DIR%Binaries"
mkdir "%PLUGIN_DIR%Binaries" >nul 2>nul
xcopy "%PACKED_PLUGIN_DIR%\Binaries\*" "%PLUGIN_DIR%Binaries\" /E /I /Y /Q >nul
if errorlevel 1 (
	echo ERROR: Failed to copy rebuilt binaries for %PLUGIN_NAME%.
	exit /b 1
)

echo Plugin %PLUGIN_NAME% rebuilt successfully.
exit /b 0

:missing_engine
echo ERROR: Unreal Engine paths were not found. Check UE_ROOT in this script.
goto end

:missing_project
echo ERROR: Could not find a .uproject file in %PROJECT_ROOT%.
goto end

:missing_plugins
echo ERROR: Could not find the Plugins folder at %PLUGIN_ROOT%.
goto end

:missing_clean_script
echo ERROR: Could not find the project clean script at %PROJECT_CLEAN_SCRIPT%.
goto end

:no_plugins
echo ERROR: No .uplugin descriptors were found below %PLUGIN_ROOT%.
goto end

:fail
echo ERROR: Per-plugin clean/build failed. See the console output above.

:end
popd
endlocal
