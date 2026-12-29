@echo off
rem x86-sockets.cmd: for an ARM64 system installed before 2026-12-29, as an administrator, once: x86 programs get
rem the Winsock protocols (TCP/IP) that only the 64-bit catalog had. The entries of both catalogs have one format.
rem Programs that are started afterwards see them; nothing changes for 64-bit programs.
setlocal
set K=HKLM\SYSTEM\CurrentControlSet\Services\WinSock2\Parameters\Protocol_Catalog9
set N=
for /f "tokens=3" %%n in ('reg query %K% /v Num_Catalog_Entries64') do set N=%%n
if "%N%"=="" echo This is not a 64-bit system: nothing to do.& exit /b 1
reg copy %K%\Catalog_Entries64 %K%\Catalog_Entries /s /f
if errorlevel 1 exit /b 1
reg add %K% /v Num_Catalog_Entries /t REG_DWORD /d %N% /f
