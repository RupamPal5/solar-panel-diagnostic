@echo off
rem Open the Surya-Jal 3D model with a tiny local server (browsers block local GLB files on file://).
cd /d "%~dp0"
start "Surya-Jal 3D server" cmd /k "py -3 -m http.server 8765 --bind 127.0.0.1"
ping -n 3 127.0.0.1 >nul
start "" "http://127.0.0.1:8765/blueprint-3d.html"
