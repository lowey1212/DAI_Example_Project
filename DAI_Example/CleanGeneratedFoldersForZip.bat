@echo off
setlocal EnableExtensions

pushd "%~dp0"
set "PROJECT_ROOT=%CD%"
set "PLUGIN_ROOT=%PROJECT_ROOT%\Plugins"

echo ==================================================
echo DAI Example Project - Clean Generated Folders
echo Project: %PROJECT_ROOT%
echo ==================================================
echo.
echo This removes generated Unreal Engine and IDE files:
echo   Binaries, DerivedDataCache, Intermediate, Saved
echo   Project and plugin .vs folders
echo   Generated .sln and .slnx files
echo   Generated FileOpenOrder folders
echo.
echo Config, Content, Source, Build resources, .uproject,
echo .uplugin, documentation, and scripts will be kept.
echo.
choice /C YN /N /M "Continue? [Y/N]: "
if errorlevel 2 goto cancelled

echo.
echo Cleaning project generated folders...
for %%G in (
    "%PROJECT_ROOT%\Binaries"
    "%PROJECT_ROOT%\DerivedDataCache"
    "%PROJECT_ROOT%\Intermediate"
    "%PROJECT_ROOT%\Saved"
    "%PROJECT_ROOT%\.vs"
) do call :RemoveFolder "%%~G"

if exist "%PLUGIN_ROOT%" (
    echo.
    echo Cleaning plugin generated folders...
    for /D %%P in ("%PLUGIN_ROOT%\*") do call :CleanPlugin "%%~fP"
)

echo.
echo Removing generated solution files...
for %%F in (
    "%PROJECT_ROOT%\*.sln"
    "%PROJECT_ROOT%\*.slnx"
    "%PROJECT_ROOT%\*.suo"
    "%PROJECT_ROOT%\*.opensdf"
    "%PROJECT_ROOT%\*.sdf"
    "%PROJECT_ROOT%\*.VC.db"
    "%PROJECT_ROOT%\*.VC.opendb"
) do (
    if exist "%%~F" (
        echo Deleting: %%~F
        del /F /Q "%%~F"
    )
)

echo.
echo Removing generated FileOpenOrder data...
for /D %%F in ("%PROJECT_ROOT%\Build\*\FileOpenOrder") do call :RemoveFolder "%%~fF"

echo.
echo Clean complete. The project is ready to zip.
echo Unreal Engine will regenerate these files when the project is next opened.
goto end

:CleanPlugin
set "PLUGIN_DIR=%~1"
echo Plugin: %~nx1
for %%G in (
    "%PLUGIN_DIR%\Binaries"
    "%PLUGIN_DIR%\DerivedDataCache"
    "%PLUGIN_DIR%\Intermediate"
    "%PLUGIN_DIR%\Saved"
    "%PLUGIN_DIR%\.vs"
) do call :RemoveFolder "%%~G"

for /D %%F in ("%PLUGIN_DIR%\Build\*\FileOpenOrder") do call :RemoveFolder "%%~fF"
exit /B 0

:RemoveFolder
if exist "%~1" (
    echo Deleting: %~1
    rmdir /S /Q "%~1"
)
exit /B 0

:cancelled
echo.
echo Cancelled. Nothing was deleted.

:end
echo.
pause
popd
endlocal
exit /B 0
