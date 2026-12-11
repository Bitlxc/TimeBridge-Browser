@echo off
if exist C:\TBDBG\REMOVE.REG REGEDIT.EXE /S C:\TBDBG\REMOVE.REG
if errorlevel 1 goto failed
echo Auto-start removed. C:\TBDBG files were kept for recovery.
goto end
:failed
echo Could not remove the auto-start entry.
:end
