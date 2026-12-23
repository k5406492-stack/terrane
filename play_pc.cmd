@echo off
rem Terrane PC test window (runs the Linux build through WSL). Extra options: --seed N --scale 2
cd /d "%~dp0"
wsl -d Ubuntu -- bash -lc "./build/terrane_pc %*"
