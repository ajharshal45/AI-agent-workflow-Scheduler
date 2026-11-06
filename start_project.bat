@echo off
title AI Agent Workflow Scheduler Launcher (Pure C++17)
echo ====================================================
echo    AI Agent Workflow Scheduler Launcher (C++17)
echo ====================================================
echo.
echo [1/2] Launching Native C++17 Backend on http://127.0.0.1:8000 ...
start "Backend Server (C++17 Native on Port 8000)" cmd /k "cd /d "%~dp0" && .\scheduler_server.exe 127.0.0.1 8000"

echo [2/2] Launching React Frontend on http://localhost:5173 ...
start "Frontend UI (Port 5173)" cmd /k "cd /d "%~dp0frontend" && npm run dev"

echo.
echo ====================================================
echo Project is running!
echo Web UI:      http://localhost:5173
echo Backend API: http://127.0.0.1:8000
echo ====================================================
pause
