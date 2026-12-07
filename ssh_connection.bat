@echo off

REM === Finestra 1: terminale 1 e 2 affiancati ===
start "" wt -M -w new ^
nt --title "LEON bootloader" wsl -d Ubuntu bash -lc "ssh -Xt lmadmin@xxx.xxx.xx.xx 'cd /home/lmadmin/Documents/01_LEON/grlib-com-nx-2024.4-b4295/task/Angelo/SystemB/bootloader && exec bash -l'" ^
; sp -V --title "GRMON Angelo" wsl -d Ubuntu bash -lc "ssh -Xt ng-medium-dev@xxx.xx.xxx.xxx 'cd ~/Documents/grmon-pro-4.1.2/linux/bin64/Angelo && exec bash -l'"

REM === Finestra 2: terminale 3 fullscreen ===
start "" wt -F -w new nt --title "Ubuntu extra" wsl -d Ubuntu --cd /home/angelo