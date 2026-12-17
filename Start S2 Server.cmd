@echo off
setlocal
title Tulip S2 CEM - koppelen en sessietest
pushd "%~dp0"
if errorlevel 1 goto folder_error
rem Starts genuine LAN pairing automatically; no firmware changes.
rem Prefer an interpreter with the server dependencies already installed.
python -c "import jsonschema, cryptography" >nul 2>nul
if not errorlevel 1 goto use_python
py -3 -c "import jsonschema, cryptography" >nul 2>nul
if not errorlevel 1 goto use_py
python -c "import sys" >nul 2>nul
if not errorlevel 1 goto use_python
py -3 -c "import sys" >nul 2>nul
if not errorlevel 1 goto use_py
echo Python was not found. Install Python 3 and reopen this launcher.
goto done
:use_python
python "tools\s2_comm_test\launch.py"
goto done
:use_py
py -3 "tools\s2_comm_test\launch.py"
:done
popd
echo.
pause
exit /b
:folder_error
echo Cannot open the project folder. Check the network share connection.
pause
exit /b 1
