# Basketball Shots (C++ / OpenGL + GLUT)

Single source file: `basketball.cpp` (2D, orthographic, fixed 1/240 s physics step).

## Build
- **Windows (MinGW + freeglut):** edit/set `FREEGLUT` then run `build_mingw.bat`; keep `freeglut.dll` next to the exe.
- **Visual Studio:** new Console project, add `basketball.cpp`, link `freeglut.lib opengl32.lib glu32.lib`.
- **Linux / macOS:** `g++ -O2 -std=c++17 basketball.cpp -o basketball -lglut -lGLU -lGL` (or use CMake).

## Controls
Up/Down angle, Left/Right power, Space shoot, 1/2/3 shooting spot, T preview on/off (+1 bonus when off),
V slow-motion replay, P pause, R restart, Esc quit.

## Rules implemented
Swept collision vs rim (2 circles) and backboard (rectangle); gravity, drag, Magnus backspin, floor bounce, energy loss;
Verlet spring-mass net that slows the ball; basket = ball crosses rim line downward between rim circles,
classified swish (3) / bank (2) / rim-in (1), +1 far spot, +1 no preview, +1 streak>=3; 1.5 s trajectory preview
(less accurate at far spots); AI defender (tracks, reacts, jumps, blocks); 5 levels (distance, time limit, moving hoop,
3 spots); replay from recorded positions; score/timer/streak/best (saved to `best.txt`); game-over/win summary.
Tune scoring in the constants at the top of the file. The optional 3D bonus is not included.
