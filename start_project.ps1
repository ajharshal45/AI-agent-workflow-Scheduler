# start_project.ps1 - Launcher for C++ Backend and React Frontend
Write-Host "=================================================" -ForegroundColor Cyan
Write-Host "   Starting AI Agent Workflow Scheduler (C++17)  " -ForegroundColor Cyan
Write-Host "=================================================" -ForegroundColor Cyan

Write-Host "Launching Native C++17 Backend on http://127.0.0.1:8000..." -ForegroundColor Yellow
Start-Process powershell -ArgumentList "-NoExit", "-Command", "Set-Location '$PSScriptRoot'; .\scheduler_server.exe 127.0.0.1 8000"

Write-Host "Launching Frontend on http://localhost:5173..." -ForegroundColor Yellow
Start-Process powershell -ArgumentList "-NoExit", "-Command", "Set-Location '$PSScriptRoot\frontend'; npm run dev"

Write-Host "=================================================" -ForegroundColor Green
Write-Host "  Servers launched successfully!" -ForegroundColor Green
Write-Host "  Frontend:  http://localhost:5173" -ForegroundColor Cyan
Write-Host "  Backend:   http://127.0.0.1:8000" -ForegroundColor Cyan
Write-Host "=================================================" -ForegroundColor Green
