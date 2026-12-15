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

## 3D version (`basketball3d.cpp`)
Build (MSYS2 UCRT64): `g++ -O2 -std=c++17 basketball3d.cpp -o basketball3d.exe -lfreeglut -lopengl32 -lglu32`
(copy the same DLLs next to the exe as for the 2D game).

3D court with lighting, bleachers and crowd, glass backboard, `glutSolidTorus` rim, line net (Verlet cloth), `glutSolidSphere` ball,
modelled player and defender, blob shadows, camera behind the player, side-on slow-motion replay camera.
The shot has two angles (heading around Y, elevation around X) so the velocity splits into vx, vy, vz; rim collision is
computed on the X-Z circle at rim height. Controls: Left/Right heading, Up/Down elevation, W/S power, Space shoot,
1/2/3 spot, T preview, V replay, P pause, R restart. Best score is saved to `best3d.txt`.
