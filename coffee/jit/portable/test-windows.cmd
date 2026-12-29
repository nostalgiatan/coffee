@echo off
setlocal
rem Run in an ARM64 MSVC developer prompt. Build beside the input object.
if "%~3"=="" (
    echo usage: test-windows.cmd cfjit.aarch64-windows.o first.cflib second.cflib 1>&2
    exit /b 2
)
set "out=%~dp1"
set "TEMP=%out%"
set "TMP=%out%"
cl.exe /nologo /c /std:c11 /W4 /WX /D_CRT_SECURE_NO_WARNINGS /DCFJIT_THREADED /I"%~dp0..\include" /Fo"%out%cfjit-host.obj" "%~dp0host.c" || exit /b 1
cl.exe /nologo /c /std:c11 /W4 /WX /D_CRT_SECURE_NO_WARNINGS /Fo"%out%cfjit-io.obj" "%~dp0io.c" || exit /b 1
cl.exe /nologo /c /std:c11 /W4 /WX /Fo"%out%cfjit-gates.obj" "%~dp0..\windows\gates.c" || exit /b 1
rem Reuse the shared mapping and exception adapter. Commit the ARM64 stack.
cl.exe /nologo /c /std:c11 /W3 /D_CRT_SECURE_NO_WARNINGS /DCFJIT_PORTABLE /Fo"%out%cfjit-process.obj" "%~dp0..\windows\process.c" || exit /b 1
cl.exe /nologo /c /std:c11 /W4 /WX /Fo"%out%cfjit-abi.obj" "%~dp0process_abi.c" || exit /b 1
link.exe /nologo /machine:arm64 /subsystem:console /stack:33554432,33554432 /out:"%out%cfjit-host.exe" "%out%cfjit-host.obj" "%out%cfjit-io.obj" "%out%cfjit-process.obj" "%out%cfjit-gates.obj" "%out%cfjit-abi.obj" "%~f1" kernel32.lib oldnames.lib || exit /b 1
"%out%cfjit-host.exe" "%~f2" "%~f3" <NUL
exit /b %errorlevel%
