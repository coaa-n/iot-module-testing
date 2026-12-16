@echo off
cd /d "%~dp0"
if not exist ".venv\Scripts\python.exe" (
    echo Python virtual environment not found. Run python -m venv .venv first.
    pause
    exit /b 1
)
if not exist "at_client.py" (
    echo Copy this launcher and serial_tool.py into IoT-Monitor-Testing first.
    pause
    exit /b 1
)
".venv\Scripts\python.exe" serial_tool.py
if errorlevel 1 pause
