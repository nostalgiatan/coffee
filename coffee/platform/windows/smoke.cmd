@echo off
setlocal
pushd "%~dp0" || exit /b 1
coffee2.exe hello.cf --no-cc --verify -o hello.exe || goto failed
hello.exe || goto failed
coffee2.exe hello.cf -j 1 --emit-lib=runtime --verify -o hello.cflib || goto failed
cfjit.exe hello.cflib || goto failed
coffee2.exe first.cf -j 1 --emit-lib=runtime --verify -o first.cflib || goto failed
coffee2.exe second.cf -j 1 --emit-lib=runtime --verify -o second.cflib || goto failed
host.exe cfjit.dll first.cflib second.cflib || goto failed
coffee2.exe plugin.cf -j 1 --emit-lib=runtime --verify -o plugin.cflib || goto failed
coffee2.exe coffee_host.cf --no-cc --verify -o coffee_host.exe || goto failed
coffee_host.exe || goto failed
echo Win64 smoke passed
popd
exit /b 0
:failed
echo Win64 smoke failed
popd
exit /b 1
