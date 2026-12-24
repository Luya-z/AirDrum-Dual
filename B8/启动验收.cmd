@echo off
cd /d "%~dp0"
python -B verify.py
if errorlevel 1 pause
