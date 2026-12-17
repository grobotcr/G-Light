@echo off
cd /d "%~dp0"
if exist "runtime\node.exe" (runtime\node.exe bridge.cjs) else (node bridge.cjs)
pause
