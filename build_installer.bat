@echo off
setlocal enabledelayedexpansion

echo ========================================
echo Building EqApoGui Installer
echo ========================================

cd /d "%~dp0"

:: Called here too, not only by build_app.bat, because windeployqt below needs the same environment
call scripts\build_env.bat || exit /b 1
echo using Qt at %QT_ROOT_DIR%

:: An environment variable overrides this path
if "%INNO_SETUP%"=="" set INNO_SETUP=C:\Program Files (x86)\Inno Setup 6

:: Verify Inno Setup exists
if not exist "%INNO_SETUP%\ISCC.exe" (
	echo ERROR: Inno Setup not found at "%INNO_SETUP%"
	exit /b 1
)

echo.
echo ========================================
echo Building the app...
echo ========================================
call scripts\build_app.bat
if errorlevel 1 (
	echo ERROR: build failed
	exit /b 1
)

:: Create deployment directory
if exist build\installer\ rmdir /s /q build\installer
mkdir build\installer\deploy

:: Copy executable
echo.
echo ========================================
echo Copying executable...
echo ========================================
copy bin\release\EqApoGui.exe build\installer\deploy\
if errorlevel 1 (
	echo ERROR: Failed to copy executable
	exit /b 1
)

:: Run windeployqt
echo.
echo ========================================
echo Running windeployqt...
echo ========================================
cd build\installer\deploy
windeployqt --release --no-translations --no-system-d3d-compiler --no-opengl-sw --no-network --no-svg --skip-plugin-types imageformats EqApoGui.exe
if errorlevel 1 (
	echo ERROR: windeployqt failed
	cd ..\..\..
	exit /b 1
)

:: Cleanup unnecessary DLLs
echo.
echo ========================================
echo Cleaning up unnecessary files...
echo ========================================

if exist opengl32sw.dll del opengl32sw.dll
if exist d3dcompiler_*.dll del d3dcompiler_*.dll
if exist d3dcompiler_*.dll del d3dcompiler_*.dll
for %%F in (
	opengl32sw.dll
	d3dcompiler_*.dll
	dx*compiler.dll
	dxil.dll
) do if exist %%F del %%F

move vc_redist.x64.exe ..\

cd ..\..\..

:: Run Inno Setup
echo.
echo ========================================
echo Creating installer with Inno Setup...
echo ========================================
"%INNO_SETUP%\ISCC.exe" installer.iss
if errorlevel 1 (
	echo ERROR: Inno Setup failed
	exit /b 1
)

echo ========================================
echo Build completed successfully!
echo ========================================
echo.

exit /b 0