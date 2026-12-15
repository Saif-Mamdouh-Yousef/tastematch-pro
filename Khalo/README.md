# Basketball Shots (C++ / OpenGL + GLUT)

## How to run
Double-click `basketball.exe` (2D) or `basketball3d.exe` (3D bonus). Keep the `.dll` files in the same folder.
Press SPACE on the menu to start; the controls are listed on screen.


Single source file: `basketball.cpp` (2D, orthographic, fixed 1/240 s physics step).

## Build
- **Windows (MinGW + freeglut):** edit/set `FREEGLUT` then run `build_mingw.bat`; keep `freeglut.dll` next to the exe.
- **Visual Studio:** new Console project, add `basketball.cpp`, link `freeglut.lib opengl32.lib glu32.lib`.
- **Linux / macOS:** `g++ -O2 -std=c++17 basketball.cpp -o basketball -lglut -lGLU -lGL` (or use CMake).

## Controls
Up/Down angle, Left/Right power, Space shoot, 1/2/3 shooting spot, T preview on/off (+1 bonus when off),
V slow-motion replay, P pause, R restart, M cinematic shot camera on/off, Esc quit.

When you shoot, the cinematic camera zooms in and follows the ball, then closes in on the rim, with frame-feedback
motion blur, a glowing ball trail, slow motion near the rim, camera shake on hits, letterbox bars and a flash on a basket.

## Rules implemented
Swept collision vs rim (2 circles) and backboard (rectangle); gravity, drag, Magnus backspin, floor bounce, energy loss;
Verlet spring-mass net that slows the ball; basket = ball crosses rim line downward between rim circles,
classified swish (3) / bank (2) / rim-in (1), +1 far spot, +1 no preview, +1 streak>=3; 1.5 s trajectory preview
(less accurate at far spots); AI defender (tracks, reacts, jumps, blocks); 5 levels (distance, time limit, moving hoop,
3 spots); replay from recorded positions; score/timer/streak/best (saved to `best.txt`); game-over/win summary.
Tune scoring in the constants at the top of the file.

**Look:** gym with a block wall, windows, sunbeams, banners and a crowd in the bleachers; perspective wood floor
with reflections and soft shadows; outlined cartoon athletes with jointed (IK) arms and legs and a jump-shot
animation; stanchion hoop with a glass board and diamond net; scoreboard HUD with an LED clock, angle gauge and
power bar; confetti on scores.

## 3D version (`basketball3d.cpp`)
Build (MSYS2 UCRT64): `g++ -O2 -std=c++17 basketball3d.cpp -o basketball3d.exe -lfreeglut -lopengl32 -lglu32`
(copy the same DLLs next to the exe as for the 2D game).

Arena with a textured wood floor and floor reflection, stencil shadows, point-light lighting with fog, textured crowd stands,
LED ad boards and court markings. Stanchion hoop with a glass backboard, `glutSolidTorus` rim, line net (Verlet cloth) and a
textured `glutSolidSphere` ball. Athletes have tapered limbs, IK-jointed arms and legs, jerseys with numbers, and shoes.
Smooth camera behind the player, side-on slow-motion replay camera. Needs a stencil buffer (freeglut provides it).
The shot has two angles (heading around Y, elevation around X) so the velocity splits into vx, vy, vz; rim collision is
computed on the X-Z circle at rim height. Controls: Left/Right heading, Up/Down elevation, W/S power, Space shoot,
1/2/3 spot, T preview, V replay, P pause, R restart. Best score is saved to `best3d.txt`.
Aiming: tap a key for small steps, hold it to move faster. C switches the camera: BEHIND (over the shooter's shoulder),
SIDE (side-on like the 2D game, best for judging elevation and power) and TOP (overhead, best for heading). The
cameras stay still while you aim. When you shoot, a cinematic camera (M toggles it) chases the ball and swings to a
close-up of the rim, with frame-feedback motion blur, a glowing ball trail, slow motion near the rim, camera shake on
rim/board/floor hits, letterbox bars and a flash on a basket. While aiming, the yellow aim line shows the first 1.5 s; the green ring marks where the ball drops through rim height.
