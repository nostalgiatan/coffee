@echo off
setlocal
pushd "%~dp0" || exit /b 1
coffee2.exe hello.cf --no-cc --verify -o hello.exe || goto failed
hello.exe || goto failed
coffee2.exe hello.cf --emit-cir --verify -o hello.cir || goto failed
cfjit.exe hello.cir || goto failed
coffee2.exe first.cf --emit-cir --verify -o first.cir || goto failed
coffee2.exe second.cf --emit-cir --verify -o second.cir || goto failed
host.exe cfjit.dll first.cir second.cir || goto failed
coffee2.exe plugin.cf --emit-cir --verify -o plugin.cir || goto failed
coffee2.exe coffee_host.cf --no-cc --verify -o coffee_host.exe || goto failed
coffee_host.exe || goto failed
echo Win64 smoke passed
popd
exit /b 0
:failed
echo Win64 smoke failed
popd
exit /b 1
