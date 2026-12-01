@echo off
python "%~dp0tools\project_mandy.py" launch --experimental
if errorlevel 1 pause
