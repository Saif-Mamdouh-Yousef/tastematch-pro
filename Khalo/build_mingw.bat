@echo off
REM Build both games with MinGW-w64 + freeglut.
REM MSYS2 UCRT64 users: just run the two g++ lines in the UCRT64 terminal (no FREEGLUT folder needed).
if "%FREEGLUT%"=="" set FREEGLUT=C:\freeglut
g++ -O2 -std=c++17 basketball.cpp -o basketball.exe -I"%FREEGLUT%\include" -L"%FREEGLUT%\lib\x64" -lfreeglut -lopengl32 -lglu32
if errorlevel 1 (echo 2D BUILD FAILED) else (echo Built basketball.exe)
g++ -O2 -std=c++17 basketball3d.cpp -o basketball3d.exe -I"%FREEGLUT%\include" -L"%FREEGLUT%\lib\x64" -lfreeglut -lopengl32 -lglu32
if errorlevel 1 (echo 3D BUILD FAILED) else (echo Built basketball3d.exe)
echo Keep the freeglut / MinGW DLLs next to the .exe files.
pause
