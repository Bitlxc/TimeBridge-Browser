@echo off
if not exist C:\TBDBG md C:\TBDBG
copy /y TBAGENT.EXE C:\TBDBG\TBAGENT.EXE
if errorlevel 1 goto failed
if not exist C:\TBDBG\AGENT.INI copy /y AGENT.INI C:\TBDBG\AGENT.INI
if errorlevel 1 goto failed
copy /y AUTORUN.REG C:\TBDBG\AUTORUN.REG
if errorlevel 1 goto failed
copy /y REMOVE.REG C:\TBDBG\REMOVE.REG
if errorlevel 1 goto failed
REGEDIT.EXE /S C:\TBDBG\AUTORUN.REG
if errorlevel 1 goto failed
C:\TBDBG\TBAGENT.EXE
goto end
:failed
echo Installation failed. Check the CD-ROM and C:\TBDBG permissions.
:end
