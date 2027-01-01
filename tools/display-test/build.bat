@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Professional\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d "%~dp0"
cl /nologo /EHsc /O2 /MT /W3 /D_CRT_SECURE_NO_WARNINGS /I ..\..\nvapi display-test.cpp /link /OUT:display-test.exe ..\..\nvapi\amd64\nvapi64.lib user32.lib advapi32.lib
cl /nologo /EHsc /O2 /MT /W3 /D_CRT_SECURE_NO_WARNINGS /I ..\..\nvapi trace.cpp /link /OUT:trace.exe ..\..\nvapi\amd64\nvapi64.lib user32.lib advapi32.lib
del trace.obj display-test.obj 2>nul
