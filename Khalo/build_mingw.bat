@echo off
REM Build with MinGW-w64 + freeglut (set FREEGLUT to your freeglut folder)
if "%FREEGLUT%"=="" set FREEGLUT=C:\freeglut
g++ -O2 -std=c++17 basketball.cpp -o basketball.exe -I"%FREEGLUT%\include" -L"%FREEGLUT%\lib\x64" -lfreeglut -lopengl32 -lglu32
if errorlevel 1 (echo BUILD FAILED) else (echo Built basketball.exe - copy freeglut.dll next to it, then run it)
pause
