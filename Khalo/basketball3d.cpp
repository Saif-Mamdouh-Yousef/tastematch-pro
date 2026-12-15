// ============================================================================
//  BASKETBALL SHOTS 3D  -  C++ / OpenGL (GLUT) college project, 3D bonus
//
//  Controls:  LEFT/RIGHT = aim heading (around Y)   UP/DOWN = elevation (around X)
//             W / S = power            SPACE = shoot
//             1/2/3 = shooting spot    T = trajectory preview on/off (bonus)
//             V = slow-motion replay   P = pause   R = restart   ESC = quit
//
//  3D version of the shot: velocity is split into vx, vy, vz from two angles
//  (heading around Y, elevation around X).  Rim = glutSolidTorus, backboard =
//  flattened cube, net = lines (Verlet spring-mass cloth), ball = sphere.
//  Rim collision is evaluated on the X-Z circle at the rim height.
//  Units are metres.  X = right, Y = up, Z = towards the camera (hoop at z=0).
//
//  Graphics: procedural textures (hardwood, ball leather, crowd), glossy floor
//  reflections, stencil planar shadows, arena lighting with fog, jointed
//  athletes posed with 2-bone IK, confetti, scoreboard HUD.
// ============================================================================
#define _USE_MATH_DEFINES
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <vector>
#include <string>
#ifdef __APPLE__
#include <GLUT/glut.h>
#else
#include <GL/glut.h>
#endif
#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif

// ----------------------------------------------------------------- constants
static const double PI = 3.14159265358979323846;
static const double G = 9.81;
static const double BR = 0.12;            // ball radius
static const double RIM_H = 3.05;         // rim height
static const double RIM_RAD = 0.23;       // rim circle radius (centre line of the torus)
static const double TUBE = 0.022;         // rim tube radius
static const double BOARD_Z = -0.38;      // front face of the backboard
static const double BOARD_HW = 0.90, BOARD_BOT = 0.15, BOARD_TOP = 0.90, BOARD_T = 0.05;
static const double DT = 1.0 / 600.0;     // fixed physics step
static const double DRAG = 0.020;         // a = -DRAG*|v|*v
static const double MAGN = 0.0065;        // Magnus lift constant
static const double BACKSPIN = 15.0;      // rad/s
static const double PREVIEW_TIME = 1.5;
static const double REPLAY_SPEED = 0.25;
static const double WALL_X = 8.6, WALL_ZB = -4.4, WALL_ZF = 15.0;   // advertising boards
static const double HOLD_FWD = 0.28, HOLD_Y = 1.90;                  // ball position in the shooter's hands
static const int PTS_SWISH = 3, PTS_BANK = 2, PTS_RIMIN = 1, BONUS_FAR = 1, BONUS_NOPREVIEW = 1;

// ------------------------------------------------------------------- levels
struct Level {
    double time; int target;
    double amp, freq;          // moving hoop: sideways amplitude (m) / speed
    double dist[3];            // distance of the 3 spots from the hoop (m)
    double ang[3];             // angle of the spots around the hoop (deg)
    double react, jump;        // defender
};
static const Level LV[5] = {
    {60,  6, 0.0, 0.0, {3.6, 4.6, 5.6}, {0, -30, 30}, 0.60, 2.4},
    {55,  8, 0.0, 0.0, {4.0, 5.0, 6.0}, {0, -30, 30}, 0.50, 2.7},
    {50,  8, 0.5, 1.1, {4.4, 5.4, 6.4}, {0, -30, 30}, 0.42, 3.0},
    {45, 10, 0.9, 1.4, {4.8, 5.8, 6.8}, {0, -30, 30}, 0.35, 3.3},
    {40, 10, 1.3, 1.8, {5.2, 6.2, 7.2}, {0, -30, 30}, 0.28, 3.6}};

// -------------------------------------------------------------------- types
struct Ball { double x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0, w = 0, ang = 0, ax = 0, az = 1; };
struct Shot { bool board = false, rim = false, scored = false, justScored = false, blocked = false; int floorBounces = 0; };
struct Frame { double x, y, z, ang, ax, az, hx; };
struct Particle { double x, y, z, vx, vy, vz, rot, vr, life; float c[3]; };
enum State { ST_MENU, ST_PLAY, ST_PAUSE, ST_CLEAR, ST_OVER, ST_WIN };

// ------------------------------------------------------------------ globals
static State state = ST_MENU;
static int level = 0, spot = 0;
static double heading = 0, elev = 52, power = 45;
static bool previewOn = true;
static double timeLeft = 60, hoopT = 0, hoopX = 0;
static int score = 0, levelScore = 0, streak = 0, bestStreak = 0, best = 0;
static int shots = 0, made = 0, nSwish = 0, nBank = 0, nRim = 0, nBlock = 0;
static bool kUp = false, kDown = false, kLeft = false, kRight = false, kW = false, kS = false;
static Ball ball; static Shot shot;
static bool inFlight = false;
static double shotTime = 0, accum = 0, shootAnim = 9;
static int stepCount = 0, lastMs = 0, winW = 1200, winH = 720;
static std::vector<Frame> rec, lastShot;
static bool replaying = false;
static double replayT = 0;
static std::string msg; static double msgTimer = 0; static float msgCol[3] = {1, 1, 1};
static std::vector<Particle> confetti;
static double frameDt = 0.016, clockT = 0;
static GLuint sceneList = 0, texWood = 0, texBall = 0, texCrowd = 0;
static GLUquadric* quad = nullptr; static GLUquadric* ballQuad = nullptr;
static bool demo = false; static double demoT = 0; static int demoPhase = 0;
static bool gShadow = false;                 // true while drawing projected shadows (no colours)
static double camE[3], camT[3], camU[3] = {0, 1, 0}; static bool camInit = false;
static int camMode = 0;
// shot cinematics: chase camera, slow motion, shake, motion blur (M toggles)
static bool cineOn = true;
static double timeScale = 1, slowHold = 0, shakeAmp = 0, shakeT = 0, flashA = 0, barsA = 0, blurAmt = 0, camFov = 50;
static GLuint blurTex = 0; static int blurTW = 0, blurTH = 0; static bool blurValid = false;                                      // C key: 0 behind, 1 side, 2 top
static const char* CAM_NAME[3] = {"BEHIND", "SIDE", "TOP"};

// net
static const int NN = 16, NR = 7;
static const double NET_SEG = 0.068;
struct NP { double x, y, z, px, py, pz; };
static NP net[NR][NN];

// defender
struct Defender { double x = 0, z = 3, jy = 0, vy = 0, timer = 0; bool air = false, armed = false; };
static Defender def;

// ------------------------------------------------------------------ helpers
static double spotX() { return LV[level].dist[spot] * sin(LV[level].ang[spot] * PI / 180.0); }
static double spotZ() { return LV[level].dist[spot] * cos(LV[level].ang[spot] * PI / 180.0); }
static double frand() { return rand() / (double)RAND_MAX; }

static void setMsg(const std::string& s, float r, float g, float b, double t = 1.8) {
    msg = s; msgCol[0] = r; msgCol[1] = g; msgCol[2] = b; msgTimer = t;
}
static void loadBest() { FILE* f = fopen("best3d.txt", "r"); if (f) { if (fscanf(f, "%d", &best) != 1) best = 0; fclose(f); } }
static void saveBest() { if (score > best) best = score; FILE* f = fopen("best3d.txt", "w"); if (f) { fprintf(f, "%d\n", best); fclose(f); } }

// direction (dx,dz) from the shooter to the hoop, rotated by the heading (right = +)
static void aimDir(double head, double& dx, double& dz) {
    double fx = -spotX(), fz = -spotZ(), l = sqrt(fx * fx + fz * fz);
    fx /= l; fz /= l;
    double a = head * PI / 180.0;
    dx = fx * cos(a) - fz * sin(a);
    dz = fx * sin(a) + fz * cos(a);
}

// ======================================================================
//  PHYSICS
// ======================================================================
struct Hit { bool hit = false; double t = 2, n[3] = {0, 0, 0}, pos[3] = {0, 0, 0}; };

// swept point (ball centre) vs axis aligned box that was expanded by the ball radius
static void sweepBox(const double p[3], const double d[3], const double mn[3], const double mx[3], Hit& h) {
    bool inside = true;
    for (int i = 0; i < 3; i++) if (p[i] <= mn[i] || p[i] >= mx[i]) inside = false;
    if (inside) {
        double bestD = 1e9; int ba = 0; double bs = 1;
        for (int i = 0; i < 3; i++) {
            double l = p[i] - mn[i], r = mx[i] - p[i];
            if (l < bestD) { bestD = l; ba = i; bs = -1; }
            if (r < bestD) { bestD = r; ba = i; bs = 1; }
        }
        if (h.t > 0) {
            h.hit = true; h.t = 0;
            for (int i = 0; i < 3; i++) { h.n[i] = 0; h.pos[i] = p[i]; }
            h.n[ba] = bs; h.pos[ba] = bs < 0 ? mn[ba] - 0.001 : mx[ba] + 0.001;
        }
        return;
    }
    double tmin = 0, tmax = 1, sg = 0; int axis = -1;
    for (int i = 0; i < 3; i++) {
        if (fabs(d[i]) < 1e-12) { if (p[i] < mn[i] || p[i] > mx[i]) return; }
        else {
            double t1 = (mn[i] - p[i]) / d[i], t2 = (mx[i] - p[i]) / d[i], s = -1;
            if (t1 > t2) { std::swap(t1, t2); s = 1; }
            if (t1 > tmin) { tmin = t1; axis = i; sg = s; }
            tmax = std::min(tmax, t2);
            if (tmin > tmax) return;
        }
    }
    if (axis < 0 || tmin >= h.t) return;
    h.hit = true; h.t = tmin;
    for (int i = 0; i < 3; i++) { h.n[i] = 0; h.pos[i] = p[i] + d[i] * tmin; }
    h.n[axis] = sg; h.pos[axis] += sg * 0.001;
}

static void stepBall(Ball& b, Shot& f, double dt, double hx) {
    double sp = sqrt(b.vx * b.vx + b.vy * b.vy + b.vz * b.vz);
    // gravity + air drag + Magnus (omega x v, omega = w*(ax,0,az))
    double ax = -DRAG * sp * b.vx - MAGN * b.w * b.az * b.vy;
    double ay = -G - DRAG * sp * b.vy + MAGN * b.w * (b.az * b.vx - b.ax * b.vz);
    double az = -DRAG * sp * b.vz + MAGN * b.w * b.ax * b.vy;
    b.vx += ax * dt; b.vy += ay * dt; b.vz += az * dt;
    b.w *= exp(-0.2 * dt); b.ang += b.w * dt;

    double prevY = b.y;
    double p[3] = {b.x, b.y, b.z};
    double d[3] = {b.vx * dt, b.vy * dt, b.vz * dt};
    for (int it = 0; it < 3; it++) {                         // swept backboard collision
        Hit ht;
        double mn[3] = {hx - BOARD_HW - BR, RIM_H - BOARD_BOT - BR, BOARD_Z - BOARD_T - BR};
        double mx[3] = {hx + BOARD_HW + BR, RIM_H + BOARD_TOP + BR, BOARD_Z + BR};
        sweepBox(p, d, mn, mx, ht);
        if (!ht.hit) { for (int i = 0; i < 3; i++) p[i] += d[i]; break; }
        for (int i = 0; i < 3; i++) p[i] = ht.pos[i];
        double vn = b.vx * ht.n[0] + b.vy * ht.n[1] + b.vz * ht.n[2];
        if (vn < 0) {
            double e = 0.72;
            if (-vn > 0.4) f.board = true;
            b.vx -= (1 + e) * vn * ht.n[0]; b.vy -= (1 + e) * vn * ht.n[1]; b.vz -= (1 + e) * vn * ht.n[2];
            b.w *= 0.6;
        }
        double left = 1.0 - ht.t;
        d[0] = b.vx * dt * left; d[1] = b.vy * dt * left; d[2] = b.vz * dt * left;
    }
    b.x = p[0]; b.y = p[1]; b.z = p[2];

    // rim: distance to the ring circle, computed on the X-Z circle at rim height
    {
        double rx = b.x - hx, rz = b.z, rho = sqrt(rx * rx + rz * rz), cx, cz;
        if (rho < 1e-6) { cx = RIM_RAD; cz = 0; } else { cx = rx / rho * RIM_RAD; cz = rz / rho * RIM_RAD; }
        double dx = rx - cx, dy = b.y - RIM_H, dz = rz - cz, dist = sqrt(dx * dx + dy * dy + dz * dz);
        double R = BR + TUBE;
        if (dist < R && dist > 1e-9) {
            double nx = dx / dist, ny = dy / dist, nz = dz / dist;
            b.x = hx + cx + nx * R; b.y = RIM_H + ny * R; b.z = cz + nz * R;
            double vn = b.vx * nx + b.vy * ny + b.vz * nz;
            if (vn < 0) {
                double e = 0.6;
                if (-vn > 0.4) f.rim = true;
                b.vx -= (1 + e) * vn * nx; b.vy -= (1 + e) * vn * ny; b.vz -= (1 + e) * vn * nz;
                b.w *= 0.6;
            }
        }
    }
    // floor
    if (b.y < BR) {
        b.y = BR;
        if (b.vy < 0) {
            if (-b.vy > 1.0) f.floorBounces++;
            b.vy = -b.vy * 0.74; if (fabs(b.vy) < 0.6) b.vy = 0;
            b.vx *= 0.93; b.vz *= 0.93; b.w *= 0.8;
        }
        double fr = exp(-0.9 * dt); b.vx *= fr; b.vz *= fr;
    }
    // advertising boards around the court
    if (b.x < -WALL_X + BR && b.vx < 0) { b.x = -WALL_X + BR; b.vx = -b.vx * 0.5; }
    if (b.x > WALL_X - BR && b.vx > 0) { b.x = WALL_X - BR; b.vx = -b.vx * 0.5; }
    if (b.z < WALL_ZB + BR && b.vz < 0) { b.z = WALL_ZB + BR; b.vz = -b.vz * 0.5; }
    if (b.z > WALL_ZF - BR && b.vz > 0) { b.z = WALL_ZF - BR; b.vz = -b.vz * 0.5; }

    // basket: centre crosses the rim plane downward inside the rim circle
    if (!f.scored && prevY > RIM_H && b.y <= RIM_H && b.vy < 0) {
        double rx = b.x - hx;
        if (rx * rx + b.z * b.z < RIM_RAD * RIM_RAD) { f.scored = true; f.justScored = true; }
    }
}

// ---- net: Verlet spring-mass cloth hanging from the rim -------------------
static double netRowR(int j) { return RIM_RAD * (1.0 - 0.36 * j / (NR - 1)); }

static void netInit(double hx) {
    for (int j = 0; j < NR; j++)
        for (int i = 0; i < NN; i++) {
            double a = 2 * PI * i / NN; NP& p = net[j][i];
            p.x = hx + netRowR(j) * cos(a); p.y = RIM_H - j * NET_SEG; p.z = netRowR(j) * sin(a);
            p.px = p.x; p.py = p.y; p.pz = p.z;
        }
}
static void netSolve(NP& a, NP& b, double rest, bool pa) {
    double dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z, d = sqrt(dx * dx + dy * dy + dz * dz);
    if (d < 1e-9) return;
    double k = (d - rest) / d, wa = pa ? 0 : 0.5, wb = pa ? 1 : 0.5;
    a.x += dx * k * wa; a.y += dy * k * wa; a.z += dz * k * wa;
    b.x -= dx * k * wb; b.y -= dy * k * wb; b.z -= dz * k * wb;
}
static int netStep(double hx, const Ball* bl) {
    for (int j = 1; j < NR; j++)
        for (int i = 0; i < NN; i++) {
            NP& p = net[j][i];
            double vx = (p.x - p.px) * 0.98, vy = (p.y - p.py) * 0.98, vz = (p.z - p.pz) * 0.98;
            p.px = p.x; p.py = p.y; p.pz = p.z;
            p.x += vx; p.y += vy - 5.0 * DT * DT; p.z += vz;
        }
    int contacts = 0;
    for (int it = 0; it < 3; it++) {
        for (int i = 0; i < NN; i++) {                      // pinned to the rim
            double a = 2 * PI * i / NN;
            net[0][i].x = hx + RIM_RAD * cos(a); net[0][i].y = RIM_H; net[0][i].z = RIM_RAD * sin(a);
        }
        for (int j = 0; j < NR; j++)
            for (int i = 0; i < NN; i++) {
                netSolve(net[j][i], net[j][(i + 1) % NN], 2 * netRowR(j) * sin(PI / NN), j == 0);
                if (j + 1 < NR) netSolve(net[j][i], net[j + 1][i], NET_SEG, j == 0);
            }
        if (bl && it == 2)
            for (int j = 1; j < NR; j++)
                for (int i = 0; i < NN; i++) {
                    NP& p = net[j][i];
                    double dx = p.x - bl->x, dy = p.y - bl->y, dz = p.z - bl->z, d = sqrt(dx * dx + dy * dy + dz * dz);
                    double m = BR + 0.01;
                    if (d < m && d > 1e-9) { p.x = bl->x + dx / d * m; p.y = bl->y + dy / d * m; p.z = bl->z + dz / d * m; contacts++; }
                }
    }
    return contacts;
}

// ---- defender ---------------------------------------------------------------
static void defenderStep() {
    const Level& L = LV[level];
    if (!def.air) {
        double tx = spotX() * 0.62 + 0.6, tz = spotZ() * 0.62;   // between the shooter and the hoop (slightly to the side)
        double sp = 1.4 + 0.3 * level, dx = tx - def.x, dz = tz - def.z, d = sqrt(dx * dx + dz * dz);
        if (d > 1e-6) { double m = std::min(d, sp * DT); def.x += dx / d * m; def.z += dz / d * m; }
    }
    if (def.armed) { def.timer -= DT; if (def.timer <= 0 && !def.air) { def.air = true; def.vy = L.jump; } }
    if (def.air) { def.jy += def.vy * DT; def.vy -= G * DT; if (def.jy <= 0) { def.jy = 0; def.air = false; def.armed = false; } }
}
static void defenderBlock(Ball& b, Shot& f) {
    if (f.blocked) return;
    double dx = b.x - def.x, dz = b.z - def.z;
    bool arms = def.armed || def.air;
    double top = def.jy + (arms ? 2.15 : 1.9) + BR;
    if (dx * dx + dz * dz < (0.40 + BR) * (0.40 + BR) && b.y > def.jy && b.y < top) {
        b.vx *= -0.3; b.vz *= -0.3; b.vy = -fabs(b.vy) * 0.2 - 1.0;
        f.blocked = true;
    }
}

// ======================================================================
//  GAME FLOW
// ======================================================================
static Ball launchBall(double head, double el, double pw) {
    Ball b; double dx, dz; aimDir(head, dx, dz);
    double v = 5.0 + 0.075 * pw, e = el * PI / 180.0;
    b.x = spotX() + dx * HOLD_FWD; b.y = HOLD_Y; b.z = spotZ() + dz * HOLD_FWD;
    b.vx = v * cos(e) * dx; b.vy = v * sin(e); b.vz = v * cos(e) * dz;
    b.w = BACKSPIN; b.ax = -dz; b.az = dx; b.ang = 0;
    return b;
}
static void startLevel(int n) {
    level = n; timeLeft = LV[n].time; levelScore = 0; hoopT = 0; hoopX = 0;
    streak = 0; inFlight = false; replaying = false; lastShot.clear(); rec.clear();
    netInit(0); def = Defender(); def.x = spotX() * 0.62 + 0.6; def.z = spotZ() * 0.62;
    msgTimer = 0; accum = 0; shootAnim = 9; confetti.clear();
}
static void startGame() {
    score = 0; shots = made = nSwish = nBank = nRim = nBlock = 0; bestStreak = 0; spot = 0;
    heading = 0; startLevel(0); state = ST_PLAY;
}
static void startReplay() { if (lastShot.size() < 3) return; replaying = true; replayT = 0; }
static void endLevel(bool cleared) {
    inFlight = false;
    if (cleared) { score += (int)(timeLeft / 5.0); state = (level == 4) ? ST_WIN : ST_CLEAR; }
    else state = ST_OVER;
    if (state != ST_CLEAR) saveBest();
    startReplay();
}
static void shoot() {
    if (inFlight || state != ST_PLAY || replaying) return;
    ball = launchBall(heading, elev, power);
    shot = Shot(); inFlight = true; shotTime = 0; stepCount = 0; rec.clear(); shots++;
    def.armed = true; def.timer = LV[level].react;
    shootAnim = 0;
}
static void spawnConfetti(double x, double y, double z, int n) {
    static const float pal[6][3] = {{1, 0.55f, 0.1f}, {1, 0.9f, 0.2f}, {0.2f, 0.5f, 1}, {1, 1, 1}, {0.9f, 0.2f, 0.3f}, {0.3f, 0.9f, 0.5f}};
    for (int i = 0; i < n; i++) {
        Particle p; double a = frand() * 2 * PI, s = 0.8 + frand() * 2.2;
        p.x = x; p.y = y; p.z = z; p.vx = cos(a) * s; p.vz = sin(a) * s; p.vy = 2.0 + frand() * 3.5;
        p.rot = frand() * 360; p.vr = (frand() - 0.5) * 900; p.life = 2.0 + frand() * 1.2;
        int k = rand() % 6; p.c[0] = pal[k][0]; p.c[1] = pal[k][1]; p.c[2] = pal[k][2];
        confetti.push_back(p);
    }
}
static void onScore() {
    int pts; std::string name;
    if (shot.rim) { pts = PTS_RIMIN; name = "RIM-IN"; nRim++; }
    else if (shot.board) { pts = PTS_BANK; name = "BANK SHOT"; nBank++; }
    else { pts = PTS_SWISH; name = "SWISH!"; nSwish++; }
    if (spot == 2 || LV[level].dist[spot] > 6.0) pts += BONUS_FAR;
    if (!previewOn) pts += BONUS_NOPREVIEW;
    streak++; if (streak > bestStreak) bestStreak = streak;
    if (streak >= 3) pts += 1;
    made++; levelScore += pts; score += pts; if (score > best) best = score;
    char buf[64]; snprintf(buf, sizeof buf, "%s  +%d", name.c_str(), pts);
    setMsg(buf, 1.0f, 0.78f, 0.2f);
    spawnConfetti(hoopX, RIM_H + 0.1, 0, shot.rim ? 70 : 140);
    slowHold = 0.6; flashA = 0.35; shakeAmp = std::max(shakeAmp, 0.05);
}
static void endShot() {
    inFlight = false;
    if (rec.size() > 2) lastShot = rec;
    if (!shot.scored) {
        streak = 0;
        if (shot.blocked) { nBlock++; setMsg("BLOCKED!", 1.0f, 0.35f, 0.3f); } else setMsg("MISS", 0.85f, 0.85f, 0.95f);
    }
    if (levelScore >= LV[level].target) endLevel(true);
}
static void flightStep() {
    double v0x = ball.vx, v0y = ball.vy, v0z = ball.vz;
    stepBall(ball, shot, DT, hoopX);
    int c = netStep(hoopX, &ball);
    if (c > 0) { double k = exp(-4.0 * DT); ball.vx *= k; ball.vz *= k; ball.vy *= exp(-2.0 * DT); }
    double dvx = ball.vx - v0x, dvy = ball.vy - v0y + G * DT, dvz = ball.vz - v0z;
    double dv = sqrt(dvx * dvx + dvy * dvy + dvz * dvz);     // sudden change = an impact
    if (dv > 1.0) shakeAmp = std::max(shakeAmp, std::min(0.10, dv * 0.016));
    defenderBlock(ball, shot);
    shotTime += DT;
    if ((stepCount++ % 10) == 0) { Frame fr = {ball.x, ball.y, ball.z, ball.ang, ball.ax, ball.az, hoopX}; rec.push_back(fr); }
    if (shot.justScored) { shot.justScored = false; onScore(); }
    double sp = sqrt(ball.vx * ball.vx + ball.vy * ball.vy + ball.vz * ball.vz);
    bool resting = ball.y <= BR + 0.01 && sp < 0.4;
    bool landed = shot.scored && ball.y <= BR + 0.01;
    if (shot.floorBounces >= 3 || resting || landed || shotTime > 8.0) endShot();
}
static void updateConfetti(double dt) {
    for (auto& p : confetti) {
        p.vy -= 4.0 * dt; double k = exp(-1.8 * dt); p.vx *= k; p.vz *= k; p.vy *= exp(-0.6 * dt);
        p.x += p.vx * dt; p.y += p.vy * dt; p.z += p.vz * dt; p.rot += p.vr * dt; p.life -= dt;
        if (p.y < 0.01) { p.y = 0.01; p.vx = p.vz = p.vy = 0; p.vr = 0; }
    }
    confetti.erase(std::remove_if(confetti.begin(), confetti.end(), [](const Particle& p) { return p.life <= 0; }), confetti.end());
}
static void update(double dt) {
    if (msgTimer > 0) msgTimer -= dt;
    // ---- shot cinematics (real time) ----
    {
        bool cine = cineOn && inFlight && state == ST_PLAY && !replaying;
        double ts = 1.0;
        if (cine) {
            double dx = ball.x - hoopX, dz = ball.z, dh = sqrt(dx * dx + dz * dz);
            if ((dh < 1.0 && fabs(ball.y - RIM_H) < 0.9 && ball.vy < 0.5) || slowHold > 0) ts = 0.3;   // bullet time at the rim
        }
        if (slowHold > 0) slowHold -= dt;
        timeScale += (ts - timeScale) * (1.0 - exp(-10.0 * dt));
        shakeAmp *= exp(-7.0 * dt); flashA *= exp(-5.0 * dt); shakeT += dt;
        barsA += ((cine ? 1.0 : 0.0) - barsA) * (1.0 - exp(-5.0 * dt));
        blurAmt += ((cine ? 0.55 : 0.0) - blurAmt) * (1.0 - exp(-(cine ? 5.0 : 14.0) * dt));
        if (!inFlight) timeScale = 1.0;
        dt *= timeScale;                                          // the game runs slower in bullet time
    }
    if (state == ST_PLAY && !inFlight && !replaying) {
        // fine control: a key starts slow and speeds up the longer it is held
        static double hH = 0, hE = 0, hP = 0;
        hH = (kLeft || kRight) ? hH + dt : 0; hE = (kUp || kDown) ? hE + dt : 0; hP = (kW || kS) ? hP + dt : 0;
        auto ramp = [](double t) { return std::min(1.0, 0.15 + t * 0.85); };
        if (kLeft) heading -= 18 * ramp(hH) * dt;
        if (kRight) heading += 18 * ramp(hH) * dt;
        if (kUp) elev += 28 * ramp(hE) * dt;
        if (kDown) elev -= 28 * ramp(hE) * dt;
        if (kW) power += 35 * ramp(hP) * dt;
        if (kS) power -= 35 * ramp(hP) * dt;
        heading = std::max(-25.0, std::min(25.0, heading));
        elev = std::max(15.0, std::min(80.0, elev));
        power = std::max(0.0, std::min(100.0, power));
    }
    if (state != ST_PAUSE) updateConfetti(dt);
    if (replaying) {
        replayT += dt * REPLAY_SPEED * 60.0;
        if (replayT >= (double)lastShot.size() + 20) { if (state == ST_PLAY) replaying = false; else replayT = 0; }
        return;
    }
    if (state != ST_PLAY) return;
    shootAnim += dt;
    timeLeft -= dt; accum += dt;
    while (accum >= DT && state == ST_PLAY) {
        accum -= DT; hoopT += DT;
        hoopX = LV[level].amp * sin(LV[level].freq * hoopT);
        defenderStep();
        if (inFlight) flightStep(); else netStep(hoopX, nullptr);
    }
    if (state == ST_PLAY && timeLeft <= 0) { timeLeft = 0; endLevel(levelScore >= LV[level].target); }
}

// ======================================================================
//  PROCEDURAL TEXTURES
// ======================================================================
static unsigned hash32(unsigned x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
static double rnd01(unsigned x) { return (hash32(x) & 0xFFFFFF) / 16777216.0; }
static double vnoise(double x, double y, unsigned s) {
    int xi = (int)floor(x), yi = (int)floor(y); double fx = x - xi, fy = y - yi;
    auto h = [&](int a, int b) { return rnd01((unsigned)a * 374761393U + (unsigned)b * 668265263U + s * 2246822519U); };
    double u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    double a = h(xi, yi) + (h(xi + 1, yi) - h(xi, yi)) * u, b = h(xi, yi + 1) + (h(xi + 1, yi + 1) - h(xi, yi + 1)) * u;
    return a + (b - a) * v;
}
static unsigned char cb(double v) { return (unsigned char)std::max(0.0, std::min(255.0, v * 255.0)); }

static GLuint uploadTex(int w, int h, const std::vector<unsigned char>& d, bool repeat) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, w, h, GL_RGB, GL_UNSIGNED_BYTE, d.data());
    return t;
}

// hardwood: 8 maple planks across, grain along the plank, random end joints
static void makeWood() {
    const int W = 512, H = 512; std::vector<unsigned char> d(W * H * 3);
    for (int py = 0; py < H; py++)
        for (int px = 0; px < W; px++) {
            int plank = px / 64, lx = px % 64;
            double tone = 0.86 + 0.26 * rnd01(plank * 911 + 7);
            double g = vnoise(lx * 0.05 + plank * 13, py * 0.005, 11) * 0.65 + vnoise(lx * 0.2 + plank * 13, py * 0.03, 23) * 0.35;
            double streak = 0.5 + 0.5 * sin(lx * 0.5 + g * 10.0);
            double b = tone * (0.9 + 0.11 * streak) * (0.93 + 0.14 * vnoise(px * 0.012, py * 0.008, 5));
            if (lx == 0 || lx == 63) b *= 0.72;
            int off = (int)(rnd01(plank * 131 + 3) * 512);
            if (((py + off) % 256) < 2) b *= 0.62;
            unsigned char* c = &d[(py * W + px) * 3];
            c[0] = cb(0.80 * b); c[1] = cb(0.56 * b); c[2] = cb(0.33 * b);
        }
    texWood = uploadTex(W, H, d, true);
}

// basketball leather: pebbled orange, two great-circle seams + two curved seams
static void makeBallTex() {
    const int W = 512, H = 256; std::vector<unsigned char> d(W * H * 3);
    for (int py = 0; py < H; py++)
        for (int px = 0; px < W; px++) {
            double th = px / (double)W * 2 * PI, ph = (py + 0.5) / H * PI - PI / 2;
            double x = cos(ph) * cos(th), y = cos(ph) * sin(th), z = sin(ph);
            double s = std::min(std::min(fabs(z), fabs(y)), fabs(fabs(x) - 0.62) * 1.25);
            double peb = 0.88 + 0.16 * rnd01(px * 7919 + py * 104729) + 0.08 * (vnoise(px * 0.08, py * 0.16, 9) - 0.5);
            double r = 0.86 * peb, g = 0.40 * peb, b = 0.12 * peb;
            if (s < 0.022) { r = 0.07; g = 0.05; b = 0.04; }
            else if (s < 0.05) { double k = 0.78 + 0.22 * (s - 0.022) / 0.028; r *= k; g *= k; b *= k; }
            unsigned char* c = &d[(py * W + px) * 3];
            c[0] = cb(r); c[1] = cb(g); c[2] = cb(b);
        }
    texBall = uploadTex(W, H, d, true);
}

// crowd: 8 rows of seated fans (heads, shirts, some with raised arms), tiles horizontally
static void makeCrowd() {
    const int W = 512, H = 256; std::vector<float> f(W * H * 3);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int ly = y % 32; float* c = &f[(y * W + x) * 3];
            double k = 0.85 + 0.15 * ly / 32.0;
            c[0] = (float)(0.05 * k); c[1] = (float)(0.06 * k); c[2] = (float)(0.11 * k);
            if (ly < 5) { c[0] = 0.13f; c[1] = 0.15f; c[2] = 0.24f; }
        }
    auto blend = [&](int x, int y, const float col[3], double a) {
        if (y < 0 || y >= H || a <= 0) return;
        x = ((x % W) + W) % W; float* c = &f[(y * W + x) * 3];
        for (int i = 0; i < 3; i++) c[i] = (float)(c[i] * (1 - a) + col[i] * a);
    };
    auto ellipse = [&](double cx, double cy, double rx, double ry, const float col[3]) {
        for (int y = (int)(cy - ry - 2); y <= (int)(cy + ry + 2); y++)
            for (int x = (int)(cx - rx - 2); x <= (int)(cx + rx + 2); x++) {
                double dx = (x + 0.5 - cx) / rx, dy = (y + 0.5 - cy) / ry, dd = sqrt(dx * dx + dy * dy);
                double cov = std::max(0.0, std::min(1.0, (1 - dd) * std::min(rx, ry) + 0.5));
                blend(x, y, col, cov);
            }
    };
    static const float shirts[8][3] = {{0.95f, 0.5f, 0.1f}, {0.15f, 0.35f, 0.85f}, {0.92f, 0.92f, 0.94f}, {0.85f, 0.15f, 0.15f},
                                       {0.12f, 0.16f, 0.35f}, {0.95f, 0.8f, 0.2f}, {0.2f, 0.65f, 0.35f}, {0.15f, 0.15f, 0.17f}};
    static const float skins[4][3] = {{0.95f, 0.78f, 0.62f}, {0.82f, 0.6f, 0.44f}, {0.6f, 0.4f, 0.27f}, {0.4f, 0.26f, 0.17f}};
    static const float hairs[3][3] = {{0.08f, 0.06f, 0.05f}, {0.35f, 0.22f, 0.1f}, {0.75f, 0.6f, 0.35f}};
    static const float seat[3] = {0.14f, 0.24f, 0.55f};
    unsigned n = 1;
    for (int r = 0; r < 8; r++)
        for (int x0 = 0; x0 < W; x0 += 16) {
            n++;
            double cx = x0 + 8 + (rnd01(n * 3) - 0.5) * 4, y0 = r * 32;
            if (rnd01(n * 5) < 0.09) { ellipse(cx, y0 + 12, 6, 7, seat); continue; }
            const float* sh = shirts[(int)(rnd01(n * 7) * 8)];
            const float* sk = skins[(int)(rnd01(n * 11) * 4)];
            if (rnd01(n * 13) < 0.16) {                       // cheering: raised arms
                ellipse(cx - 5.6, y0 + 20, 1.4, 6, sk); ellipse(cx + 5.6, y0 + 20, 1.4, 6, sk);
            }
            ellipse(cx, y0 + 11, 5.6, 7.5, sh);
            ellipse(cx, y0 + 20.5, 3.4, 3.8, sk);
            if (rnd01(n * 17) < 0.8) ellipse(cx, y0 + 22.6, 3.5, 2.0, hairs[(int)(rnd01(n * 19) * 3)]);
        }
    std::vector<unsigned char> d(W * H * 3);
    for (size_t i = 0; i < f.size(); i++) d[i] = cb(f[i]);
    texCrowd = uploadTex(W, H, d, true);
}

// ======================================================================
//  DRAWING HELPERS
// ======================================================================
static void col(double r, double g, double b, double a = 1.0) { if (!gShadow) glColor4d(r, g, b, a); }
static void colv(const float c[3]) { col(c[0], c[1], c[2]); }
static void box(double cx, double cy, double cz, double sx, double sy, double sz) {
    glPushMatrix(); glTranslated(cx, cy, cz); glScaled(sx, sy, sz); glutSolidCube(1.0); glPopMatrix();
}
static void ellipsoid(double x, double y, double z, double rx, double ry, double rz, int n = 18) {
    glPushMatrix(); glTranslated(x, y, z); glScaled(rx, ry, rz); gluSphere(quad, 1.0, n, n * 2 / 3); glPopMatrix();
}
static void sphere(double x, double y, double z, double r, int n = 16) { ellipsoid(x, y, z, r, r, r, n); }
// tapered limb from a to b with rounded joints
static void limbT(const double a[3], const double b[3], double r0, double r1, int seg = 14) {
    double dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2], len = sqrt(dx * dx + dy * dy + dz * dz);
    if (len < 1e-6) return;
    glPushMatrix(); glTranslated(a[0], a[1], a[2]);
    if (fabs(dx) + fabs(dy) < 1e-9) { if (dz < 0) glRotated(180, 1, 0, 0); }
    else glRotated(acos(dz / len) * 180.0 / PI, -dy, dx, 0);
    gluCylinder(quad, r0, r1, len, seg, 1);
    glPopMatrix();
    sphere(a[0], a[1], a[2], r0, seg); sphere(b[0], b[1], b[2], r1, seg);
}
static void limbT(double ax, double ay, double az, double bx, double by, double bz, double r0, double r1, int seg = 14) {
    double a[3] = {ax, ay, az}, b[3] = {bx, by, bz}; limbT(a, b, r0, r1, seg);
}
static double strokeLen(const std::string& s, void* font) { double w = 0; for (char c : s) w += glutStrokeWidth(font, c); return w; }
// stroke text in the XY plane, centred at the origin, given height in metres / pixels
static void strokeCentered(const std::string& s, double h, void* font = GLUT_STROKE_ROMAN) {
    double sc = h / 119.05, w = strokeLen(s, font);
    glPushMatrix(); glScaled(sc, sc, sc); glTranslated(-w / 2, 0, 0);
    for (char c : s) glutStrokeCharacter(font, c);
    glPopMatrix();
}

// 2-bone IK: shoulder s, target t, bone lengths, pole direction -> elbow e
static void ik(const double s[3], const double t[3], double L1, double L2, const double pole[3], double e[3]) {
    double d[3] = {t[0] - s[0], t[1] - s[1], t[2] - s[2]}, dl = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (dl < 1e-6) { e[0] = s[0]; e[1] = s[1] - L1; e[2] = s[2]; return; }
    double dir[3] = {d[0] / dl, d[1] / dl, d[2] / dl};
    double dd = std::max(fabs(L1 - L2) + 1e-4, std::min(dl, L1 + L2 - 1e-4));
    double a = (L1 * L1 - L2 * L2 + dd * dd) / (2 * dd), h = sqrt(std::max(0.0, L1 * L1 - a * a));
    double pd = pole[0] * dir[0] + pole[1] * dir[1] + pole[2] * dir[2];
    double pp[3] = {pole[0] - dir[0] * pd, pole[1] - dir[1] * pd, pole[2] - dir[2] * pd};
    double pl = sqrt(pp[0] * pp[0] + pp[1] * pp[1] + pp[2] * pp[2]);
    if (pl < 1e-6) { pp[0] = 0; pp[1] = -1; pp[2] = 0; pl = 1; }
    for (int i = 0; i < 3; i++) e[i] = s[i] + dir[i] * a + pp[i] / pl * h;
}

// ======================================================================
//  ATHLETES
// ======================================================================
struct Look { float jersey[3], trim[3], shorts[3], skin[3], hair[3], shoe[3]; const char* num; bool band; };
struct Pose { double hipY, lf[3], rf[3], lh[3], rh[3]; };
static const Look SHOOTER = {{0.12f, 0.36f, 0.86f}, {1.0f, 0.62f, 0.12f}, {0.10f, 0.28f, 0.72f}, {0.80f, 0.58f, 0.42f}, {0.08f, 0.06f, 0.05f}, {0.97f, 0.97f, 0.97f}, "7", true};
static const Look DEFENDER = {{0.82f, 0.12f, 0.14f}, {0.98f, 0.98f, 0.98f}, {0.70f, 0.08f, 0.10f}, {0.52f, 0.34f, 0.22f}, {0.06f, 0.05f, 0.04f}, {0.12f, 0.12f, 0.14f}, "23", false};

enum PoseMode { P_IDLE, P_HOLD, P_SHOOT, P_GUARD, P_BLOCK };
static void set3(double v[3], double x, double y, double z) { v[0] = x; v[1] = y; v[2] = z; }

// body space: figure faces -Z, feet on y = 0
static Pose makePose(PoseMode m, double t, double el) {
    Pose p; double crouch = 0.1;
    set3(p.lf, -0.14, 0.09, 0.03); set3(p.rf, 0.14, 0.09, -0.07);
    if (m == P_HOLD) crouch = 0.18;
    if (m == P_GUARD) { crouch = 0.55; set3(p.lf, -0.24, 0.09, 0.02); set3(p.rf, 0.24, 0.09, -0.04); }
    if (m == P_SHOOT && t < 0.6) crouch = 0.05;
    p.hipY = 0.99 - 0.16 * crouch;
    double hy = p.hipY;
    switch (m) {
    case P_IDLE: set3(p.lh, -0.3, hy - 0.02, -0.04); set3(p.rh, 0.3, hy - 0.02, -0.04); break;
    case P_HOLD: set3(p.lh, -0.12, HOLD_Y - 0.01, -HOLD_FWD + 0.01); set3(p.rh, 0.05, HOLD_Y - 0.07, -HOLD_FWD + 0.1); break;
    case P_SHOOT: {
        double k = std::min(1.0, t / 0.15);                        // blend from set point to follow-through
        double a = std::min(80.0, el + 22) * PI / 180.0;
        double rx = 0.06, ry = hy + 0.44 + 0.57 * sin(a), rz = -0.57 * cos(a);
        double lx = -0.12, ly = hy + 0.44 + 0.5 * sin(a), lz = -0.5 * cos(a) + 0.04;
        set3(p.rh, 0.05 + (rx - 0.05) * k, (HOLD_Y - 0.07) + (ry - (HOLD_Y - 0.07)) * k, (-HOLD_FWD + 0.1) + (rz + HOLD_FWD - 0.1) * k);
        set3(p.lh, -0.12 + (lx + 0.12) * k, (HOLD_Y - 0.01) + (ly - HOLD_Y + 0.01) * k, (-HOLD_FWD + 0.01) + (lz + HOLD_FWD - 0.01) * k);
        if (t > 1.4) { double u = std::min(1.0, (t - 1.4) / 0.5);    // arms come down slowly
            for (int i = 0; i < 3; i++) { double idle[2][3] = {{-0.3, hy - 0.02, -0.04}, {0.3, hy - 0.02, -0.04}};
                p.lh[i] += (idle[0][i] - p.lh[i]) * u; p.rh[i] += (idle[1][i] - p.rh[i]) * u; } }
        break; }
    case P_GUARD: set3(p.lh, -0.56, hy + 0.36, -0.16); set3(p.rh, 0.56, hy + 0.36, -0.16); break;
    case P_BLOCK: set3(p.lh, -0.2, hy + 1.0, -0.1); set3(p.rh, 0.2, hy + 1.0, -0.1); break;
    }
    return p;
}

static void drawAthlete(double x, double z, double yawDeg, double jy, const Look& L, const Pose& P) {
    glPushMatrix(); glTranslated(x, jy, z); glRotated(yawDeg, 0, 1, 0);
    double hy = P.hipY;
    // legs
    for (int s = -1; s <= 1; s += 2) {
        double hip[3] = {s * 0.1, hy, 0}, knee[3];
        const double* foot = s < 0 ? P.lf : P.rf;
        double pole[3] = {s * 0.15, 0, -1};
        ik(hip, foot, 0.47, 0.47, pole, knee);
        colv(L.skin); limbT(hip, knee, 0.082, 0.062); limbT(knee, foot, 0.06, 0.043);
        double sk[3]; for (int i = 0; i < 3; i++) sk[i] = foot[i] + (knee[i] - foot[i]) * 0.32;
        col(0.96, 0.96, 0.96); limbT(foot, sk, 0.047, 0.05);                       // socks
        double sh[3]; for (int i = 0; i < 3; i++) sh[i] = hip[i] + (knee[i] - hip[i]) * 0.58;
        colv(L.shorts); limbT(hip, sh, 0.112, 0.104);                               // shorts leg
        double tr[3]; for (int i = 0; i < 3; i++) tr[i] = hip[i] + (knee[i] - hip[i]) * 0.54;
        colv(L.trim); limbT(tr, sh, 0.107, 0.106);                                  // shorts trim
        colv(L.shoe); ellipsoid(foot[0], 0.065 + (foot[1] - 0.09), foot[2] - 0.05, 0.068, 0.058, 0.14);
        col(0.15, 0.15, 0.17); ellipsoid(foot[0], 0.024 + (foot[1] - 0.09), foot[2] - 0.05, 0.072, 0.024, 0.15);
        colv(L.trim); ellipsoid(foot[0] + s * 0.05, 0.07 + (foot[1] - 0.09), foot[2] - 0.04, 0.03, 0.025, 0.07);
    }
    // pelvis + torso (elliptical tapered jersey)
    colv(L.shorts); ellipsoid(0, hy + 0.03, 0, 0.205, 0.12, 0.135);
    colv(L.jersey);
    glPushMatrix(); glTranslated(0, hy + 0.04, 0); glRotated(-90, 1, 0, 0); glScaled(1, 0.62, 1);
    gluCylinder(quad, 0.175, 0.215, 0.42, 22, 2); glPopMatrix();
    ellipsoid(0, hy + 0.46, 0, 0.235, 0.075, 0.135);
    colv(L.trim); limbT(-0.205, hy + 0.36, 0, -0.205, hy + 0.06, 0, 0.012, 0.012, 6); limbT(0.205, hy + 0.36, 0, 0.205, hy + 0.06, 0, 0.012, 0.012, 6);
    ellipsoid(0, hy + 0.5, -0.01, 0.085, 0.03, 0.075);                               // collar
    // neck, head, hair, ears, nose
    colv(L.skin); limbT(0, hy + 0.46, 0, 0, hy + 0.6, 0, 0.056, 0.052);
    ellipsoid(0, hy + 0.71, 0, 0.105, 0.125, 0.112, 22);
    ellipsoid(0.103, hy + 0.71, 0.01, 0.022, 0.036, 0.026); ellipsoid(-0.103, hy + 0.71, 0.01, 0.022, 0.036, 0.026);
    ellipsoid(0, hy + 0.695, -0.108, 0.02, 0.028, 0.025);
    colv(L.hair); ellipsoid(0, hy + 0.752, 0.016, 0.112, 0.092, 0.115, 18);
    if (L.band) { colv(L.trim); glPushMatrix(); glTranslated(0, hy + 0.76, 0.005); glRotated(90, 1, 0, 0); glutSolidTorus(0.013, 0.108, 8, 24); glPopMatrix(); }
    // arms
    for (int s = -1; s <= 1; s += 2) {
        double sh[3] = {s * 0.215, hy + 0.44, 0}, el[3];
        const double* hand = s < 0 ? P.lh : P.rh;
        double pole[3] = {s * 1.0, -0.7, 0.5};
        ik(sh, hand, 0.31, 0.29, pole, el);
        colv(L.jersey); ellipsoid(s * 0.2, hy + 0.445, 0, 0.075, 0.065, 0.085);    // shoulder strap
        colv(L.skin); limbT(sh, el, 0.058, 0.047); limbT(el, hand, 0.046, 0.037);
        double wb[3]; for (int i = 0; i < 3; i++) wb[i] = hand[i] + (el[i] - hand[i]) * 0.2;
        colv(L.trim); limbT(hand, wb, 0.042, 0.044, 10);                             // wristband
        colv(L.skin); ellipsoid(hand[0], hand[1], hand[2], 0.046, 0.05, 0.042);
    }
    // jersey numbers on the back (+Z) and front (-Z)
    if (!gShadow) {
        glDisable(GL_LIGHTING); glDisable(GL_LIGHT0);
        for (int side = 0; side < 2; side++) {
            glPushMatrix();
            glTranslated(0, hy + 0.17, side == 0 ? 0.131 : -0.131);
            if (side == 1) glRotated(180, 0, 1, 0);
            col(0.03, 0.03, 0.05); glLineWidth(6.0f); strokeCentered(L.num, 0.17);
            colv(L.trim); glLineWidth(3.5f); strokeCentered(L.num, 0.17);
            glPopMatrix();
        }
        glLineWidth(1.0f); glEnable(GL_LIGHT0); glEnable(GL_LIGHTING);
    }
    glPopMatrix();
}

// ======================================================================
//  WORLD
// ======================================================================
static void floorTile(double x0, double z0, double x1, double z1, double y, bool tex) {
    glBegin(GL_QUADS); glNormal3d(0, 1, 0);
    if (tex) { glTexCoord2d(x0 / 1.6, z1 / 3.2); }
    glVertex3d(x0, y, z1);
    if (tex) { glTexCoord2d(x1 / 1.6, z1 / 3.2); }
    glVertex3d(x1, y, z1);
    if (tex) { glTexCoord2d(x1 / 1.6, z0 / 3.2); }
    glVertex3d(x1, y, z0);
    if (tex) { glTexCoord2d(x0 / 1.6, z0 / 3.2); }
    glVertex3d(x0, y, z0);
    glEnd();
}
static void paintRect(double x0, double z0, double x1, double z1, double y) {     // subdivided so lighting stays smooth
    for (double x = x0; x < x1 - 1e-9; x += 0.5)
        for (double z = z0; z < z1 - 1e-9; z += 0.5) floorTile(x, z, std::min(x + 0.5, x1), std::min(z + 0.5, z1), y, false);
}
static void stripe(double x1, double z1, double x2, double z2, double w) {
    double dx = x2 - x1, dz = z2 - z1, l = sqrt(dx * dx + dz * dz);
    if (l < 1e-9) return;
    double nx = -dz / l * w / 2, nz = dx / l * w / 2;
    glBegin(GL_QUADS); glNormal3d(0, 1, 0);
    glVertex3d(x1 - nx, 0.006, z1 - nz); glVertex3d(x2 - nx, 0.006, z2 - nz);
    glVertex3d(x2 + nx, 0.006, z2 + nz); glVertex3d(x1 + nx, 0.006, z1 + nz); glEnd();
}
static void arcStripe(double cx, double cz, double r, double a0, double a1, double w, int n = 48) {
    for (int i = 0; i < n; i++) {
        double t0 = a0 + (a1 - a0) * i / n, t1 = a0 + (a1 - a0) * (i + 1) / n;
        stripe(cx + r * cos(t0), cz + r * sin(t0), cx + r * cos(t1), cz + r * sin(t1), w);
    }
}
static void adText(const char* s, double x, double y, double z, double rotY, float r, float g, float b) {
    glPushMatrix(); glTranslated(x, y, z); glRotated(rotY, 0, 1, 0);
    glColor3f(r * 0.35f, g * 0.35f, b * 0.35f); glLineWidth(7.0f); strokeCentered(s, 0.42);
    glColor3f(r, g, b); glLineWidth(3.0f); strokeCentered(s, 0.42);
    glPopMatrix(); glLineWidth(1.0f);
}

static void buildScene() {
    sceneList = glGenLists(1);
    glNewList(sceneList, GL_COMPILE);
    const double HX = 7.5, Z0 = -1.575;
    // ---- hardwood floor (semi transparent so the reflection shows through) ----
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, texWood);
    glColor4f(1, 1, 1, 0.84f);
    for (double x = -WALL_X; x < WALL_X - 1e-9; x += 0.5)
        for (double z = WALL_ZB; z < WALL_ZF - 1e-9; z += 0.5)
            floorTile(x, z, std::min(x + 0.5, WALL_X), std::min(z + 0.5, WALL_ZF), 0, true);
    glDisable(GL_TEXTURE_2D);
    // ---- apron (out of bounds) and painted key ----
    glColor4f(0.07f, 0.12f, 0.30f, 0.9f);
    paintRect(-WALL_X, WALL_ZB, WALL_X, Z0, 0.002);
    paintRect(-WALL_X, Z0, -HX, WALL_ZF, 0.002); paintRect(HX, Z0, WALL_X, WALL_ZF, 0.002);
    glColor4f(0.10f, 0.26f, 0.68f, 0.78f); paintRect(-2.45, Z0, 2.45, 4.225, 0.003);
    glColor4f(1.0f, 0.55f, 0.1f, 0.55f);                                              // centre circle
    glBegin(GL_TRIANGLE_FAN); glNormal3d(0, 1, 0); glVertex3d(0, 0.003, 12.0);
    for (int i = 0; i <= 48; i++) glVertex3d(1.8 * cos(2 * PI * i / 48), 0.003, 12.0 + 1.8 * sin(2 * PI * i / 48));
    glEnd();
    // ---- court lines ----
    glColor4f(0.97f, 0.97f, 0.97f, 1.0f);
    const double W = 0.06;
    stripe(-HX, Z0, HX, Z0, W); stripe(-HX, Z0, -HX, WALL_ZF, W); stripe(HX, Z0, HX, WALL_ZF, W);
    stripe(-2.45, Z0, -2.45, 4.225, W); stripe(2.45, Z0, 2.45, 4.225, W); stripe(-2.45, 4.225, 2.45, 4.225, W);
    stripe(-1.8, 4.225, 1.8, 4.225, W);
    for (int i = 1; i <= 4; i++) { stripe(-2.45, 0.6 + i * 0.85, -2.65, 0.6 + i * 0.85, 0.05); stripe(2.45, 0.6 + i * 0.85, 2.65, 0.6 + i * 0.85, 0.05); }
    arcStripe(0, 4.225, 1.8, 0, PI, W);
    for (int i = 0; i < 12; i++) arcStripe(0, 4.225, 1.8, PI + i * PI / 12, PI + i * PI / 12 + PI / 24, W, 3);   // dashed half
    double a = acos(6.6 / 6.75);
    stripe(-6.6, Z0, -6.6, 6.75 * sin(a), W); stripe(6.6, Z0, 6.6, 6.75 * sin(a), W);
    arcStripe(0, 0, 6.75, a, PI - a, W, 90);
    arcStripe(0, 0, 1.25, 0, PI, W, 24);
    arcStripe(0, 12.0, 1.8, 0, 2 * PI, W, 48);
    // ---- baseline floor logo ----
    glDisable(GL_LIGHTING);
    glPushMatrix(); glTranslated(0, 0.008, -2.6); glRotated(-90, 1, 0, 0);
    glColor4f(1.0f, 0.6f, 0.15f, 0.95f); glLineWidth(9.0f); strokeCentered("KHALO", 0.95);
    glPopMatrix(); glLineWidth(1.0f);

    // ---- arena shell: dark walls + ceiling, vertex colour gradient ----
    const double AX = 17, AZ0 = -12, AZ1 = 21, AY = 14;
    glBegin(GL_QUADS);
    auto wallQ = [&](double x0, double z0, double x1, double z1) {
        glColor3f(0.05f, 0.06f, 0.11f); glVertex3d(x0, 0, z0); glVertex3d(x1, 0, z1);
        glColor3f(0.012f, 0.014f, 0.03f); glVertex3d(x1, AY, z1); glVertex3d(x0, AY, z0);
    };
    wallQ(-AX, AZ0, AX, AZ0); wallQ(AX, AZ1, -AX, AZ1); wallQ(-AX, AZ1, -AX, AZ0); wallQ(AX, AZ0, AX, AZ1);
    glColor3f(0.01f, 0.012f, 0.025f);
    glVertex3d(-AX, AY, AZ0); glVertex3d(AX, AY, AZ0); glVertex3d(AX, AY, AZ1); glVertex3d(-AX, AY, AZ1);
    glEnd();
    // LED ribbon around the arena + ceiling lights
    glColor3f(1.0f, 0.5f, 0.1f);
    box(0, 8.2, AZ0 + 0.05, 2 * AX, 0.25, 0.05); box(-AX + 0.05, 8.2, 4.5, 0.05, 0.25, AZ1 - AZ0); box(AX - 0.05, 8.2, 4.5, 0.05, 0.25, AZ1 - AZ0);
    for (int i = -1; i <= 1; i++)
        for (int j = 0; j < 3; j++) {
            glColor3f(1.0f, 0.96f, 0.86f); box(i * 6.0, AY - 0.15, -4 + j * 8.0, 1.8, 0.1, 0.7);
            glColor3f(0.25f, 0.25f, 0.3f); box(i * 6.0, AY - 0.05, -4 + j * 8.0, 2.0, 0.1, 0.9);
        }
    // ---- stands with crowd texture ----
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, texCrowd);
    glColor3f(0.58f, 0.58f, 0.66f);
    glBegin(GL_QUADS);
    // behind the baseline
    glTexCoord2d(-16 / 17.6, 0); glVertex3d(-16, 0.95, WALL_ZB - 0.3);
    glTexCoord2d(16 / 17.6, 0); glVertex3d(16, 0.95, WALL_ZB - 0.3);
    glTexCoord2d(16 / 17.6, 1.35); glVertex3d(16, 7.6, -11.0);
    glTexCoord2d(-16 / 17.6, 1.35); glVertex3d(-16, 7.6, -11.0);
    // sides
    for (int s = -1; s <= 1; s += 2) {
        double xa = s * (WALL_X + 0.3), xb = s * 16.0;
        glTexCoord2d(WALL_ZB / 17.6, 0); glVertex3d(xa, 0.95, WALL_ZB - 0.3);
        glTexCoord2d(20.0 / 17.6, 0); glVertex3d(xa, 0.95, 20.0);
        glTexCoord2d(20.0 / 17.6, 1.35); glVertex3d(xb, 7.6, 20.0);
        glTexCoord2d(WALL_ZB / 17.6, 1.35); glVertex3d(xb, 7.6, WALL_ZB - 6.0);
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
    // stand fronts (below the crowd, behind the boards)
    glColor3f(0.04f, 0.05f, 0.09f);
    box(0, 0.48, WALL_ZB - 0.32, 2 * 16, 0.96, 0.05);
    box(-(WALL_X + 0.32), 0.48, 8, 0.05, 0.96, 24); box(WALL_X + 0.32, 0.48, 8, 0.05, 0.96, 24);
    // ---- LED advertising boards ----
    glColor3f(0.02f, 0.025f, 0.06f);
    box(0, 0.45, WALL_ZB - 0.12, 2 * WALL_X + 0.4, 0.9, 0.2);
    box(-WALL_X - 0.1, 0.45, 5.3, 0.2, 0.9, WALL_ZF - WALL_ZB + 0.2); box(WALL_X + 0.1, 0.45, 5.3, 0.2, 0.9, WALL_ZF - WALL_ZB + 0.2);
    glColor3f(1.0f, 0.5f, 0.1f);
    box(0, 0.905, WALL_ZB - 0.12, 2 * WALL_X + 0.4, 0.02, 0.21);
    box(-WALL_X - 0.1, 0.905, 5.3, 0.21, 0.02, WALL_ZF - WALL_ZB + 0.2); box(WALL_X + 0.1, 0.905, 5.3, 0.21, 0.02, WALL_ZF - WALL_ZB + 0.2);
    adText("KHALO ARENA", -5.4, 0.25, WALL_ZB - 0.01, 0, 1.0f, 0.6f, 0.15f);
    adText("BASKETBALL SHOTS", 0, 0.25, WALL_ZB - 0.01, 0, 1.0f, 1.0f, 1.0f);
    adText("C++  OPENGL", 5.4, 0.25, WALL_ZB - 0.01, 0, 0.3f, 0.7f, 1.0f);
    const char* sideAds[4] = {"KHALO", "SWISH!", "3 POINTS", "OPENGL"};
    for (int i = 0; i < 4; i++) {
        float r = (i % 2) ? 1.0f : 1.0f, g = (i % 2) ? 1.0f : 0.6f, b = (i % 2) ? 1.0f : 0.15f;
        adText(sideAds[i], -WALL_X + 0.01, 0.25, -1.0 + i * 4.0, 90, r, g, b);
        adText(sideAds[(i + 2) % 4], WALL_X - 0.01, 0.25, -1.0 + i * 4.0, -90, r, g, b);
    }
    glEnable(GL_LIGHTING);
    glEndList();
}

static void drawBall(double x, double y, double z, double ang, double ax, double az) {
    glPushMatrix(); glTranslated(x, y, z);
    glRotated(ang * 180.0 / PI, ax, 0, az);
    if (!gShadow) {
        col(1, 1, 1);
        glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, texBall);
        GLfloat sp[] = {0.45f, 0.45f, 0.45f, 1}; glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, sp); glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 30);
        gluSphere(ballQuad, BR, 36, 24);
        GLfloat sp0[] = {0.18f, 0.18f, 0.18f, 1}; glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, sp0); glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 35);
        glDisable(GL_TEXTURE_2D);
    } else gluSphere(quad, BR, 16, 10);
    glPopMatrix();
}

static void drawHoopStructure(double hx, bool withGlass) {
    // stanchion: base, padding, pole, truss arms
    col(0.09, 0.1, 0.14); box(0, 0.42, -2.35, 1.0, 0.84, 1.3);
    col(0.12, 0.14, 0.24); box(0, 0.42, -1.68, 1.06, 0.86, 0.08);
    col(1.0, 0.5, 0.1); box(0, 0.86, -2.35, 1.06, 0.04, 1.36); box(0, 0.42, -1.635, 1.06, 0.04, 0.02);
    col(0.18, 0.19, 0.23); limbT(0, 0.84, -2.2, 0, 3.55, -2.2, 0.1, 0.09, 18);
    col(0.12, 0.14, 0.24); limbT(0, 0.9, -2.2, 0, 2.1, -2.2, 0.15, 0.15, 18);
    col(0.22, 0.23, 0.27);
    limbT(0, 3.5, -2.2, hx, 3.48, -0.62, 0.065, 0.06);
    limbT(0, 2.75, -2.2, hx, 3.0, -0.62, 0.05, 0.05);
    limbT(hx, 3.0, -0.62, hx, 3.48, -0.62, 0.05, 0.05);
    box(hx, RIM_H + 0.3, BOARD_Z - BOARD_T - 0.12, 0.6, 0.55, 0.12);              // mounting plate
    // backboard frame (silver) + bottom padding
    double yb = RIM_H - BOARD_BOT, yt = RIM_H + BOARD_TOP, zc = BOARD_Z - BOARD_T / 2;
    col(0.78, 0.8, 0.84);
    box(hx, yt - 0.02, zc, 2 * BOARD_HW, 0.04, BOARD_T + 0.01); box(hx, yb + 0.02, zc, 2 * BOARD_HW, 0.04, BOARD_T + 0.01);
    box(hx - BOARD_HW + 0.02, (yt + yb) / 2, zc, 0.04, yt - yb, BOARD_T + 0.01); box(hx + BOARD_HW - 0.02, (yt + yb) / 2, zc, 0.04, yt - yb, BOARD_T + 0.01);
    col(0.06, 0.06, 0.08); box(hx, yb - 0.04, zc, 2 * BOARD_HW + 0.04, 0.08, BOARD_T + 0.06);
    // target square
    col(0.92, 0.92, 0.95); double fz = BOARD_Z + 0.004;
    box(hx, RIM_H + 0.0, fz, 0.59, 0.045, 0.006); box(hx, RIM_H + 0.45, fz, 0.59, 0.045, 0.006);
    box(hx - 0.295, RIM_H + 0.225, fz, 0.045, 0.495, 0.006); box(hx + 0.295, RIM_H + 0.225, fz, 0.045, 0.495, 0.006);
    // rim: torus + flange + braces
    col(0.98, 0.38, 0.05);
    GLfloat sp[] = {0.6f, 0.6f, 0.6f, 1}; if (!gShadow) { glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, sp); glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 60); }
    glPushMatrix(); glTranslated(hx, RIM_H, 0); glRotated(90, 1, 0, 0); glutSolidTorus(TUBE, RIM_RAD, 14, 48); glPopMatrix();
    box(hx, RIM_H - 0.03, BOARD_Z + 0.03, 0.2, 0.14, 0.05);
    limbT(hx - 0.07, RIM_H, -RIM_RAD + 0.01, hx - 0.06, RIM_H - 0.04, BOARD_Z + 0.05, 0.014, 0.014, 8);
    limbT(hx + 0.07, RIM_H, -RIM_RAD + 0.01, hx + 0.06, RIM_H - 0.04, BOARD_Z + 0.05, 0.014, 0.014, 8);
    for (int i = 0; i < NN; i += 2) {                                               // net hooks
        double a = 2 * PI * i / NN;
        box(hx + RIM_RAD * cos(a), RIM_H - 0.018, RIM_RAD * sin(a), 0.012, 0.03, 0.012);
    }
    if (!gShadow) { GLfloat sp0[] = {0.18f, 0.18f, 0.18f, 1}; glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, sp0); glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 35); }
    if (withGlass) {                                                                // tinted glass, drawn last
        glDepthMask(GL_FALSE);
        col(0.72, 0.85, 0.95, 0.26);
        box(hx, (yt + yb) / 2, zc, 2 * BOARD_HW - 0.08, yt - yb - 0.08, BOARD_T * 0.6);
        glDepthMask(GL_TRUE);
    }
}

static void drawNet(double dx) {
    glDisable(GL_LIGHTING); glLineWidth(1.8f);
    glPushMatrix(); glTranslated(dx, 0, 0);
    glBegin(GL_LINES);
    for (int j = 0; j + 1 < NR; j++)
        for (int i = 0; i < NN; i++) {
            int k = (i + 1) % NN; double sh = 0.96 - 0.05 * j;
            glColor4d(sh, sh, sh, 0.95);
            glVertex3d(net[j][i].x, net[j][i].y, net[j][i].z); glVertex3d(net[j + 1][k].x, net[j + 1][k].y, net[j + 1][k].z);
            glVertex3d(net[j][k].x, net[j][k].y, net[j][k].z); glVertex3d(net[j + 1][i].x, net[j + 1][i].y, net[j + 1][i].z);
        }
    glEnd();
    glBegin(GL_LINE_LOOP); glColor4d(0.85, 0.85, 0.88, 0.95);
    for (int i = 0; i < NN; i++) glVertex3d(net[NR - 1][i].x, net[NR - 1][i].y, net[NR - 1][i].z);
    glEnd();
    glPopMatrix(); glLineWidth(1.0f); glEnable(GL_LIGHTING);
}

static void drawPreview() {
    double s = (LV[level].dist[spot] - 3.0) / 4.4;           // error grows with distance
    double eh = 3.0 * s * sin(heading * 0.8 + elev * 0.3 + power * 0.1);
    double ee = 4.0 * s * sin(elev * 0.9 + power * 0.37);
    double ep = 6.0 * s * cos(elev * 0.5 + power * 0.61 + heading);
    Ball b = launchBall(heading + eh, elev + ee, std::max(0.0, std::min(100.0, power + ep)));
    Shot f; int steps = (int)(PREVIEW_TIME / DT);
    std::vector<Ball> pts; pts.push_back(b);
    bool cross = false; double cx = 0, cz = 0;
    for (int st = 1; st <= steps; st++) {
        double py = b.y;
        stepBall(b, f, DT, hoopX);
        if (st % 6 == 0) pts.push_back(b);
        if (!cross && py >= RIM_H && b.y < RIM_H && b.vy < 0) { cross = true; cx = b.x; cz = b.z; }
    }
    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_LINE_BIT | GL_POINT_BIT);
    glDisable(GL_LIGHTING); glDisable(GL_FOG); glDisable(GL_TEXTURE_2D); glDepthFunc(GL_ALWAYS); glDepthMask(GL_FALSE); glEnable(GL_POINT_SMOOTH); glEnable(GL_LINE_SMOOTH);
    int n = (int)pts.size();
    // dark outline, then a bright core, fading out toward the end
    glLineWidth(9.0f); glBegin(GL_LINE_STRIP);
    for (int i = 0; i < n; i++) { glColor4d(0.0, 0.0, 0.0, 0.75 * (1.0 - 0.6 * i / (double)n)); glVertex3d(pts[i].x, pts[i].y, pts[i].z); }
    glEnd();
    glLineWidth(5.0f); glBegin(GL_LINE_STRIP);
    for (int i = 0; i < n; i++) { glColor4d(1.0, 0.86, 0.1, 1.0 - 0.55 * i / (double)n); glVertex3d(pts[i].x, pts[i].y, pts[i].z); }
    glEnd();
    // white beads every 0.1 s so the speed along the arc can be read
    glPointSize(9.0f); glBegin(GL_POINTS);
    for (int i = 10; i < n; i += 10) { glColor4d(0, 0, 0, 0.8); glVertex3d(pts[i].x, pts[i].y, pts[i].z); }
    glEnd();
    glPointSize(5.0f); glBegin(GL_POINTS);
    for (int i = 10; i < n; i += 10) { glColor4d(1, 1, 1, 1); glVertex3d(pts[i].x, pts[i].y, pts[i].z); }
    glEnd(); glPointSize(1.0f);
    // where the ball drops through rim height: a ring the size of the ball
    if (cross) {
        for (int pass = 0; pass < 2; pass++) {
            glLineWidth(pass ? 3.0f : 6.0f);
            if (pass) glColor4d(0.2, 1.0, 0.4, 1.0); else glColor4d(0, 0, 0, 0.8);
            glBegin(GL_LINE_LOOP);
            for (int k = 0; k < 24; k++) { double a = 2 * PI * k / 24; glVertex3d(cx + BR * cos(a), RIM_H, cz + BR * sin(a)); }
            glEnd();
        }
    }
    glPopAttrib();
}

static void drawSpots() {
    glDisable(GL_LIGHTING);
    for (int i = 0; i < 3; i++) {
        double x = LV[level].dist[i] * sin(LV[level].ang[i] * PI / 180.0), z = LV[level].dist[i] * cos(LV[level].ang[i] * PI / 180.0);
        bool sel = i == spot;
        double pulse = sel ? 0.75 + 0.25 * sin(clockT * 5) : 0.45;
        glBegin(GL_TRIANGLE_STRIP);
        for (int k = 0; k <= 32; k++) {
            double a = 2 * PI * k / 32;
            if (sel) glColor4d(1.0, 0.75, 0.15, pulse); else glColor4d(1, 1, 1, pulse);
            glVertex3d(x + 0.36 * cos(a), 0.01, z + 0.36 * sin(a));
            glVertex3d(x + 0.28 * cos(a), 0.01, z + 0.28 * sin(a));
        }
        glEnd();
        char b[2] = {(char)('1' + i), 0};
        glPushMatrix(); glTranslated(x, 0.012, z + 0.1); glRotated(-90, 1, 0, 0);
        if (sel) glColor4d(1.0, 0.75, 0.15, 1); else glColor4d(1, 1, 1, 0.7);
        glLineWidth(3.0f); strokeCentered(b, 0.22); glLineWidth(1.0f);
        glPopMatrix();
    }
    glEnable(GL_LIGHTING);
}

static void drawConfetti() {
    glDisable(GL_LIGHTING);
    glBegin(GL_QUADS);
    for (const auto& p : confetti) {
        double a = std::min(1.0, p.life), r = p.rot * PI / 180, c = cos(r) * 0.03, s = sin(r) * 0.03;
        double sh = 0.75 + 0.25 * fabs(cos(r * 2));
        glColor4d(p.c[0] * sh, p.c[1] * sh, p.c[2] * sh, a);
        glVertex3d(p.x - c, p.y - s, p.z + s * 0.5); glVertex3d(p.x + s, p.y - c, p.z - c * 0.5);
        glVertex3d(p.x + c, p.y + s, p.z - s * 0.5); glVertex3d(p.x - s, p.y + c, p.z + c * 0.5);
    }
    glEnd();
    glEnable(GL_LIGHTING);
}

// ---- actors: everything that moves (also used for the reflection + shadow passes)
static bool replayActive() { return replaying && !lastShot.empty(); }
static int replayIndex() { return replayActive() ? std::min((int)replayT, (int)lastShot.size() - 1) : 0; }
static double currentHoopX() { return replayActive() ? lastShot[replayIndex()].hx : hoopX; }

static void drawActors() {
    double dx, dz; aimDir(heading, dx, dz);
    double yaw = atan2(-dx, -dz) * 180.0 / PI;
    // shooter
    PoseMode pm = P_HOLD; double jy = 0;
    if (inFlight || (replayActive() && state == ST_PLAY)) { pm = P_SHOOT; if (shootAnim < 0.6) jy = 0.3 * sin(PI * shootAnim / 0.6); }
    if (state == ST_OVER || state == ST_WIN || state == ST_CLEAR) pm = P_IDLE;
    drawAthlete(spotX(), spotZ(), yaw, jy, SHOOTER, makePose(pm, shootAnim, elev));
    // defender faces the shooter
    double fx = spotX() - def.x, fz = spotZ() - def.z;
    double dyaw = atan2(-fx, -fz) * 180.0 / PI;
    drawAthlete(def.x, def.z, dyaw, def.jy, DEFENDER, makePose((def.armed || def.air) ? P_BLOCK : P_GUARD, 0, 0));
    // ball
    if (replayActive()) { const Frame& f = lastShot[replayIndex()]; drawBall(f.x, f.y, f.z, f.ang, f.ax, f.az); }
    else if (inFlight) drawBall(ball.x, ball.y, ball.z, ball.ang, ball.ax, ball.az);
    else if (state == ST_PLAY || state == ST_PAUSE || state == ST_MENU) drawBall(spotX() + dx * HOLD_FWD, HOLD_Y, spotZ() + dz * HOLD_FWD, 0, -dz, dx);
}

static void setLights() {
    GLfloat l0p[] = {0.0f, 9.0f, 3.0f, 1.0f}, l0d[] = {1.0f, 0.95f, 0.86f, 1}, l0s[] = {0.7f, 0.7f, 0.65f, 1};
    GLfloat l1p[] = {-2.0f, 6.0f, 16.0f, 1.0f}, l1d[] = {0.32f, 0.36f, 0.45f, 1};
    GLfloat l2p[] = {0.3f, 0.6f, -1.0f, 0.0f}, l2d[] = {0.22f, 0.2f, 0.26f, 1};
    glLightfv(GL_LIGHT0, GL_POSITION, l0p); glLightfv(GL_LIGHT0, GL_DIFFUSE, l0d); glLightfv(GL_LIGHT0, GL_SPECULAR, l0s);
    glLightf(GL_LIGHT0, GL_CONSTANT_ATTENUATION, 0.55f); glLightf(GL_LIGHT0, GL_QUADRATIC_ATTENUATION, 0.0045f);
    glLightfv(GL_LIGHT1, GL_POSITION, l1p); glLightfv(GL_LIGHT1, GL_DIFFUSE, l1d);
    glLightfv(GL_LIGHT2, GL_POSITION, l2p); glLightfv(GL_LIGHT2, GL_DIFFUSE, l2d);
}

static void shadowMatrix(GLfloat m[16], const GLfloat lp[4]) {
    const GLfloat pl[4] = {0, 1, 0, -0.004f};                    // plane y = 0.004
    GLfloat dot = pl[0] * lp[0] + pl[1] * lp[1] + pl[2] * lp[2] + pl[3] * lp[3];
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++) m[c * 4 + r] = (r == c ? dot : 0) - lp[r] * pl[c];
}

static void setupCamera() {
    double aspect = winW / (double)winH, fov = 50;
    double e[3], t[3], up[3] = {0, 1, 0};
    bool snap = false;
    if (state == ST_MENU) {
        double a = 0.6 * sin(0.18 * clockT);
        e[0] = 9.0 * sin(a); e[1] = 3.2 + 0.6 * sin(0.3 * clockT); e[2] = 9.0 * cos(a) + 1.0; t[0] = 0; t[1] = 2.3; t[2] = 0;
        snap = true;
    } else if (replayActive()) {
        const Frame& s = lastShot[0];
        double dx = -s.x, dz = -s.z, l = sqrt(dx * dx + dz * dz); dx /= l; dz /= l;
        double mx = s.x * 0.5, mz = s.z * 0.5, off = l * 0.85 + 2.6; fov = 46;
        e[0] = mx + (-dz) * off; e[2] = mz + dx * off; e[1] = 2.3; t[0] = mx; t[1] = 2.4; t[2] = mz;
    } else {
        // steady cameras that do not turn with the aim, so the aim line moves against the hoop
        double fx = hoopX - spotX(), fz = -spotZ(), d = sqrt(fx * fx + fz * fz); fx /= d; fz /= d;
        double side = spotX() > 0.5 ? -1.0 : 1.0;                  // the side toward mid-court
        double rx = -fz * side, rz = fx * side;
        double mx = (spotX() + hoopX) * 0.5, mz = spotZ() * 0.5;   // halfway to the hoop
        if (camMode == 0) {                                        // behind the shooter
            e[0] = spotX() - fx * 4.4 + rx * 2.6; e[1] = 3.3; e[2] = spotZ() - fz * 4.4 + rz * 2.6;
            t[0] = spotX() + fx * d * 0.5; t[1] = 2.3; t[2] = spotZ() + fz * d * 0.5;
            fov = 52;
        } else if (camMode == 1) {                                 // side-on, like the 2D game
            double off = d * 0.95 + 3.2;
            e[0] = mx + rx * off; e[1] = 2.6; e[2] = mz + rz * off;
            t[0] = mx; t[1] = 2.7; t[2] = mz;
            fov = 56;
        } else {                                                   // top-down, shot goes "up" the screen
            e[0] = mx - fx * 0.2; e[1] = d * 1.25 + 6.5; e[2] = mz - fz * 0.2;
            t[0] = mx + fx * 1.1; t[1] = 0.0; t[2] = mz + fz * 1.1;
            up[0] = fx; up[1] = 0; up[2] = fz;
            fov = 50;
        }
        if (cineOn && inFlight) {
            // cinematic: chase the ball, then swing round to a close-up of the rim as it arrives
            double ux = -fz, uz = fx;                               // always the same side for the shot
            double chE[3] = {ball.x - fx * 2.4 + ux * 1.5, ball.y + 0.7, ball.z - fz * 2.4 + uz * 1.5};
            double chT[3] = {ball.x + (hoopX - ball.x) * 0.3, ball.y + (RIM_H - ball.y) * 0.3, ball.z + (0 - ball.z) * 0.3};
            double rmE[3] = {hoopX + ux * 2.3 - fx * 1.7, RIM_H + 0.45, uz * 2.3 - fz * 1.7};
            double rmT[3] = {hoopX + (ball.x - hoopX) * 0.3, RIM_H - 0.15 + (ball.y - RIM_H) * 0.3, ball.z * 0.3};
            double dx = ball.x - hoopX, dz = ball.z, dh = sqrt(dx * dx + dz * dz);
            double w = std::max(0.0, std::min(1.0, (3.4 - dh) / 2.2)); w = w * w * (3 - 2 * w);
            for (int i = 0; i < 3; i++) { e[i] = chE[i] + (rmE[i] - chE[i]) * w; t[i] = chT[i] + (rmT[i] - chT[i]) * w; }
            up[0] = 0; up[1] = 1; up[2] = 0;
            fov = 60 - 18 * w;
            e[1] = std::max(0.5, e[1]);
        }
        e[0] = std::max(-WALL_X + 0.8, std::min(WALL_X - 0.8, e[0]));
        e[2] = std::max(WALL_ZB + 0.8, std::min(WALL_ZF - 0.8, e[2]));
    }
    if (!camInit || snap) { for (int i = 0; i < 3; i++) { camE[i] = e[i]; camT[i] = t[i]; camU[i] = up[i]; } camFov = fov; camInit = true; }
    else {
        double k = 1.0 - exp(-(cineOn && inFlight ? 7.0 : 6.0) * frameDt);
        for (int i = 0; i < 3; i++) { camE[i] += (e[i] - camE[i]) * k; camT[i] += (t[i] - camT[i]) * k; camU[i] += (up[i] - camU[i]) * k; }
        camFov += (fov - camFov) * k;
    }
    // camera shake (not fed back into the smoothed camera)
    double sx = shakeAmp * sin(shakeT * 53.0), sy = shakeAmp * sin(shakeT * 41.0 + 1.3), sz = shakeAmp * sin(shakeT * 47.0 + 2.1);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); gluPerspective(camFov, aspect, 0.1, 90.0);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    gluLookAt(camE[0] + sx * 0.5, camE[1] + sy * 0.5, camE[2] + sz * 0.5, camT[0] + sx, camT[1] + sy, camT[2] + sz, camU[0], camU[1], camU[2]);
}

static void drawWorld() {
    double hx = currentHoopX(), netShift = hx - hoopX;
    // 1) mirrored scene under the glossy floor
    glPushMatrix(); glScaled(1, -1, 1); setLights(); glFrontFace(GL_CW);
    drawHoopStructure(hx, false); drawActors(); drawNet(netShift);
    glFrontFace(GL_CCW); glPopMatrix(); setLights();
    // 2) static arena (floor is blended over the reflection)
    glCallList(sceneList);
    // 3) planar shadows (stencil: every pixel darkened once)
    {
        GLfloat lp[4] = {0.0f, 9.0f, 3.0f, 1.0f}, m[16]; shadowMatrix(m, lp);
        glEnable(GL_STENCIL_TEST); glStencilFunc(GL_EQUAL, 0, 0xFF); glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
        glDisable(GL_LIGHTING); glDepthMask(GL_FALSE);
        glColor4f(0.0f, 0.0f, 0.02f, 0.45f); gShadow = true;
        glPushMatrix(); glMultMatrixf(m); drawHoopStructure(hx, false); drawActors(); glPopMatrix();
        gShadow = false; glDepthMask(GL_TRUE); glEnable(GL_LIGHTING); glDisable(GL_STENCIL_TEST);
    }
    drawSpots();
    double dx, dz; aimDir(heading, dx, dz);
    if (state == ST_PLAY && !inFlight && !replayActive()) {        // aim arrow on the floor
        glDisable(GL_LIGHTING);
        double sx = spotX() + dx * 0.45, sz = spotZ() + dz * 0.45, ex = spotX() + dx * 1.9, ez = spotZ() + dz * 1.9, px = -dz * 0.06, pz = dx * 0.06;
        glBegin(GL_QUADS); glColor4d(1, 0.75, 0.15, 0.0); glVertex3d(sx - px, 0.012, sz - pz); glVertex3d(sx + px, 0.012, sz + pz);
        glColor4d(1, 0.75, 0.15, 0.8); glVertex3d(ex + px, 0.012, ez + pz); glVertex3d(ex - px, 0.012, ez - pz); glEnd();
        glBegin(GL_TRIANGLES); glVertex3d(ex - px * 3, 0.012, ez - pz * 3); glVertex3d(ex + px * 3, 0.012, ez + pz * 3); glVertex3d(ex + dx * 0.3, 0.012, ez + dz * 0.3); glEnd();
        glEnable(GL_LIGHTING);
    }
    // 4) real objects
    drawHoopStructure(hx, false);
    drawActors();
    drawNet(netShift);
    if (replayActive()) {
        glDisable(GL_LIGHTING); int ri = replayIndex();
        glLineWidth(3.0f); glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= ri; i++) { double a = 0.2 + 0.8 * i / (double)(ri + 1); glColor4d(1.0, 0.8, 0.25, a); glVertex3d(lastShot[i].x, lastShot[i].y, lastShot[i].z); }
        glEnd(); glLineWidth(1.0f); glEnable(GL_LIGHTING);
    }
    if (previewOn && state == ST_PLAY && !inFlight && !replayActive()) drawPreview();
    if (inFlight && !replayActive() && rec.size() > 1) {          // glowing streak behind the ball
        glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_LINE_BIT | GL_COLOR_BUFFER_BIT);
        glDisable(GL_LIGHTING); glDisable(GL_TEXTURE_2D); glDepthMask(GL_FALSE); glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        int n = (int)rec.size(), first = std::max(0, n - 22);
        for (int pass = 0; pass < 2; pass++) {
            glLineWidth(pass ? 4.0f : 11.0f); glBegin(GL_LINE_STRIP);
            for (int i = first; i < n; i++) {
                double a = (i - first + 1) / (double)(n - first + 1);
                if (pass) glColor4d(1.0, 0.95, 0.8, a * 0.8); else glColor4d(1.0, 0.5, 0.1, a * 0.35);
                glVertex3d(rec[i].x, rec[i].y, rec[i].z);
            }
            glVertex3d(ball.x, ball.y, ball.z);
            glEnd();
        }
        glPopAttrib();
    }
    drawConfetti();
    drawHoopStructure(hx, true);                                  // glass last (transparent)
}

// ======================================================================
//  HUD (pixel coordinates)
// ======================================================================
static void roundRect(double x, double y, double w, double h, double r, const float top[4], const float bot[4], bool outline = false) {
    glBegin(outline ? GL_LINE_LOOP : GL_POLYGON);
    const double cx[4] = {x + w - r, x + r, x + r, x + w - r}, cy[4] = {y + h - r, y + h - r, y + r, y + r};
    for (int c = 0; c < 4; c++)
        for (int i = 0; i <= 6; i++) {
            double a = (c * 90 + i * 15) * PI / 180, px = cx[c] + r * cos(a), py = cy[c] + r * sin(a), k = (py - y) / h;
            glColor4f(bot[0] + (top[0] - bot[0]) * (float)k, bot[1] + (top[1] - bot[1]) * (float)k, bot[2] + (top[2] - bot[2]) * (float)k, bot[3] + (top[3] - bot[3]) * (float)k);
            glVertex2d(px, py);
        }
    glEnd();
}
static void panel(double x, double y, double w, double h, double r = 12) {
    const float t[4] = {0.10f, 0.13f, 0.26f, 0.88f}, b[4] = {0.03f, 0.04f, 0.10f, 0.92f}, o[4] = {1.0f, 0.55f, 0.15f, 0.9f};
    roundRect(x, y, w, h, r, t, b); glLineWidth(2.0f); roundRect(x, y, w, h, r, o, o, true); glLineWidth(1.0f);
}
static void text(double x, double y, const std::string& s, void* font = GLUT_BITMAP_HELVETICA_12) {
    glRasterPos2d(x, y); for (char c : s) glutBitmapCharacter(font, c);
}
static int textW(const std::string& s, void* font) { int w = 0; for (char c : s) w += glutBitmapWidth(font, c); return w; }
static void textC(double cx, double y, const std::string& s, void* font = GLUT_BITMAP_HELVETICA_18) { text(cx - textW(s, font) / 2.0, y, s, font); }
static void bigText(double cx, double y, double h, const std::string& s, const float c[3], float lw = 4.0f, void* font = GLUT_STROKE_ROMAN, double alpha = 1.0) {
    glPushMatrix(); glTranslated(cx, y, 0);
    glColor4d(0, 0, 0, 0.75 * alpha); glLineWidth(lw + 5); strokeCentered(s, h, font);
    glColor4d(c[0], c[1], c[2], alpha); glLineWidth(lw); strokeCentered(s, h, font);
    glPopMatrix(); glLineWidth(1.0f);
}

static void drawHUD() {
    char b[160];
    static const float white[3] = {1, 1, 1}, amber[3] = {1.0f, 0.72f, 0.15f}, red[3] = {1.0f, 0.3f, 0.25f};
    // ---- scoreboard ----
    double sw = 600, sh = 84, sx = winW / 2.0 - sw / 2, sy = winH - sh - 10;
    panel(sx, sy, sw, sh, 14);
    col(1, 1, 1, 0.12); glBegin(GL_LINES); glVertex2d(sx + 190, sy + 12); glVertex2d(sx + 190, sy + sh - 12); glVertex2d(sx + 410, sy + 12); glVertex2d(sx + 410, sy + sh - 12); glEnd();
    col(0.7, 0.75, 0.9); textC(sx + 95, sy + sh - 22, "SCORE", GLUT_BITMAP_HELVETICA_12);
    snprintf(b, sizeof b, "%d", score); bigText(sx + 95, sy + 14, 40, b, white, 4.0f);
    {   // LED clock
        const float lt[4] = {0.0f, 0.0f, 0.0f, 0.9f}; roundRect(sx + 215, sy + 10, 170, sh - 20, 8, lt, lt);
        int tl = (int)ceil(std::max(0.0, timeLeft));
        snprintf(b, sizeof b, "%d:%02d", tl / 60, tl % 60);
        bool low = timeLeft < 10 && state == ST_PLAY;
        double a = low ? 0.55 + 0.45 * fabs(sin(clockT * 6)) : 1.0;
        bigText(sx + 300, sy + 22, 42, b, low ? red : amber, 4.5f, GLUT_STROKE_MONO_ROMAN, a);
    }
    col(0.7, 0.75, 0.9); textC(sx + 505, sy + sh - 22, "LEVEL", GLUT_BITMAP_HELVETICA_12);
    snprintf(b, sizeof b, "%d/5", level + 1); bigText(sx + 505, sy + 34, 26, b, white, 3.0f);
    {   // goal progress bar
        double bx = sx + 440, by = sy + 14, bw = 130, bh = 12, f = std::min(1.0, levelScore / (double)LV[level].target);
        const float bg[4] = {0.15f, 0.17f, 0.28f, 1}; roundRect(bx, by, bw, bh, 6, bg, bg);
        if (f > 0) { const float ft[4] = {1.0f, 0.75f, 0.25f, 1}, fb[4] = {0.95f, 0.45f, 0.08f, 1}; roundRect(bx, by, std::max(12.0, bw * f), bh, 6, ft, fb); }
        snprintf(b, sizeof b, "%d / %d", levelScore, LV[level].target); col(1, 1, 1); textC(bx + bw / 2, by + 2, b, GLUT_BITMAP_HELVETICA_10);
    }
    // stats pill
    {
        const float t[4] = {0.03f, 0.04f, 0.1f, 0.75f};
        snprintf(b, sizeof b, "STREAK %d     BEST %d     MADE %d/%d", streak, best, made, shots);
        int w = textW(b, GLUT_BITMAP_HELVETICA_12) + 40; roundRect(winW / 2.0 - w / 2, sy - 30, w, 24, 12, t, t);
        if (streak >= 3) col(1.0, 0.65, 0.2); else col(0.85, 0.88, 1.0);
        textC(winW / 2.0, sy - 22, b, GLUT_BITMAP_HELVETICA_12);
    }

    // ---- aim widget (bottom left) ----
    double ax = 18, ay = 46, aw = 300, ah = 160;
    panel(ax, ay, aw, ah);
    double cx = ax + 26, cy = ay + 34, R = 108;
    glLineWidth(10.0f); glBegin(GL_LINE_STRIP);
    for (int i = 0; i <= 45; i++) { double a = i * 2 * PI / 180; double k = i / 45.0; glColor4d(0.3 + 0.7 * k, 0.6 + 0.2 * (1 - k), 1.0 - 0.8 * k, 0.35); glVertex2d(cx + R * cos(a), cy + R * sin(a)); }
    glEnd(); glLineWidth(1.0f);
    col(1, 1, 1, 0.6);
    glBegin(GL_LINES);
    for (int d = 0; d <= 90; d += 15) { double a = d * PI / 180; glVertex2d(cx + (R - 12) * cos(a), cy + (R - 12) * sin(a)); glVertex2d(cx + (R + 7) * cos(a), cy + (R + 7) * sin(a)); }
    glEnd();
    {   double a = elev * PI / 180;
        glLineWidth(4.0f); col(1.0, 0.65, 0.15); glBegin(GL_LINES); glVertex2d(cx, cy); glVertex2d(cx + (R + 4) * cos(a), cy + (R + 4) * sin(a)); glEnd(); glLineWidth(1.0f);
        glBegin(GL_TRIANGLE_FAN); glVertex2d(cx, cy); for (int i = 0; i <= 16; i++) glVertex2d(cx + 7 * cos(i * PI / 8), cy + 7 * sin(i * PI / 8)); glEnd();
    }
    col(0.7, 0.75, 0.9); text(ax + 150, ay + ah - 30, "ELEVATION", GLUT_BITMAP_HELVETICA_12);
    snprintf(b, sizeof b, "%d", (int)(elev + 0.5)); bigText(ax + 196, ay + ah - 66, 30, b, white, 3.0f);
    col(0.7, 0.75, 0.9); text(ax + 150, ay + 74, "HEADING", GLUT_BITMAP_HELVETICA_12);
    {   double hx0 = ax + 150, hx1 = ax + aw - 18, hy = ay + 58, m = hx0 + (hx1 - hx0) * (heading + 25) / 50.0;
        const float bg[4] = {0.15f, 0.17f, 0.28f, 1}; roundRect(hx0, hy - 4, hx1 - hx0, 8, 4, bg, bg);
        col(1, 1, 1, 0.5); glBegin(GL_LINES); glVertex2d((hx0 + hx1) / 2, hy - 8); glVertex2d((hx0 + hx1) / 2, hy + 8); glEnd();
        col(1.0, 0.65, 0.15); glBegin(GL_TRIANGLE_FAN); glVertex2d(m, hy); for (int i = 0; i <= 16; i++) glVertex2d(m + 8 * cos(i * PI / 8), hy + 8 * sin(i * PI / 8)); glEnd();
        snprintf(b, sizeof b, "%+d", (int)floor(heading + 0.5)); col(1, 1, 1); text(hx1 - 26, ay + 74, b, GLUT_BITMAP_HELVETICA_12);
    }
    snprintf(b, sizeof b, "SPOT %d  %.1fm   PREVIEW %s", spot + 1, LV[level].dist[spot], previewOn ? "ON" : "OFF (+1)");
    col(0.85, 0.88, 1.0); text(ax + 150, ay + 22, b, GLUT_BITMAP_HELVETICA_10);

    // ---- power meter (right) ----
    double pw = 74, ph = 300, px = winW - pw - 18, py = 46;
    panel(px, py, pw, ph);
    double bx = px + 24, by = py + 46, bw = 26, bh = ph - 92;
    const float bg[4] = {0.12f, 0.14f, 0.24f, 1}; roundRect(bx, by, bw, bh, 8, bg, bg);
    double fh = bh * power / 100.0;
    if (fh > 2) {
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= 10; i++) {
            double k = i / 10.0, yy = by + fh * k, pk = power / 100.0 * k;
            glColor4d(std::min(1.0, 0.2 + 1.6 * pk), std::min(1.0, 1.7 - 1.5 * pk), 0.2, 1);
            glVertex2d(bx + 2, yy); glVertex2d(bx + bw - 2, yy);
        }
        glEnd();
    }
    col(1, 1, 1, 0.35); glBegin(GL_LINES);
    for (int i = 1; i < 10; i++) { double yy = by + bh * i / 10.0; glVertex2d(bx - 6, yy); glVertex2d(bx, yy); }
    glEnd();
    col(0.7, 0.75, 0.9); textC(px + pw / 2, py + ph - 26, "POWER", GLUT_BITMAP_HELVETICA_12);
    snprintf(b, sizeof b, "%d%%", (int)(power + 0.5)); col(1, 1, 1); textC(px + pw / 2, py + 18, b, GLUT_BITMAP_HELVETICA_18);

    // ---- controls hint ----
    {
        const float t[4] = {0.02f, 0.03f, 0.08f, 0.65f};
        char h[200];
        snprintf(h, sizeof h, "LEFT/RIGHT heading   UP/DOWN elevation   W/S power   SPACE shoot   C camera: %s   M cinema: %s   1-3 spot   T preview   V replay   P pause   R restart", CAM_NAME[camMode], cineOn ? "ON" : "OFF");
        int w = textW(h, GLUT_BITMAP_HELVETICA_12) + 30; roundRect(winW / 2.0 - w / 2, 8, w, 24, 12, t, t);
        col(0.85, 0.88, 1.0, 0.95); textC(winW / 2.0, 15, h, GLUT_BITMAP_HELVETICA_12);
    }
    // ---- big messages ----
    if (msgTimer > 0 && state == ST_PLAY) {
        double age = 1.8 - msgTimer, s = 1.0 + 0.5 * exp(-age * 9.0), a = std::min(1.0, msgTimer / 0.4);
        glPushMatrix(); glTranslated(winW / 2.0, winH * 0.44, 0); glScaled(s, s, 1);
        bigText(0, 0, 58, msg, msgCol, 6.0f, GLUT_STROKE_ROMAN, a);
        glPopMatrix();
    }
    if (replayActive()) {
        const float t[4] = {0.75f, 0.08f, 0.1f, 0.9f};
        roundRect(winW / 2.0 - 110, sy - 66, 220, 28, 14, t, t);
        if (fmod(clockT, 1.0) < 0.6) { col(1, 1, 1); glBegin(GL_TRIANGLE_FAN); glVertex2d(winW / 2.0 - 86, sy - 52); for (int i = 0; i <= 16; i++) glVertex2d(winW / 2.0 - 86 + 6 * cos(i * PI / 8), sy - 52 + 6 * sin(i * PI / 8)); glEnd(); }
        col(1, 1, 1); textC(winW / 2.0 + 10, sy - 58, "REPLAY  x0.25", GLUT_BITMAP_HELVETICA_18);
    }
}

static void drawOverlay() {
    char b[160];
    static const float orange[3] = {1.0f, 0.6f, 0.15f}, white[3] = {1, 1, 1}, green[3] = {0.4f, 1.0f, 0.5f}, gold[3] = {1.0f, 0.85f, 0.25f}, red[3] = {1.0f, 0.35f, 0.3f};
    if (state == ST_MENU) {
        const float shade[4] = {0, 0, 0, 0.35f}; roundRect(-10, -10, winW + 20, winH + 20, 1, shade, shade);
        double pw = 640, ph = 430, px = winW / 2.0 - pw / 2, py = winH / 2.0 - ph / 2 - 10;
        panel(px, py, pw, ph, 18);
        bigText(winW / 2.0, py + ph - 72, 46, "BASKETBALL SHOTS", orange, 5.0f);
        bigText(winW / 2.0, py + ph - 112, 26, "3D ARENA", white, 3.0f);
        const char* l[][2] = {{"LEFT / RIGHT", "aim heading"}, {"UP / DOWN", "elevation"}, {"W / S", "power"}, {"SPACE", "shoot"},
                              {"1 / 2 / 3", "shooting spot"}, {"T", "trajectory preview"}, {"V", "slow-motion replay"}, {"P / R", "pause / restart"}};
        for (int i = 0; i < 8; i++) {
            double x = px + 70 + (i % 2) * 280, y = py + ph - 165 - (i / 2) * 34;
            const float kt[4] = {0.2f, 0.24f, 0.4f, 1}; roundRect(x - 8, y - 8, textW(l[i][0], GLUT_BITMAP_HELVETICA_12) + 16, 24, 6, kt, kt);
            col(1, 0.8, 0.4); text(x, y, l[i][0], GLUT_BITMAP_HELVETICA_12);
            col(0.9, 0.92, 1.0); text(x + textW(l[i][0], GLUT_BITMAP_HELVETICA_12) + 18, y, l[i][1], GLUT_BITMAP_HELVETICA_12);
        }
        col(0.8, 0.83, 0.95);
        textC(winW / 2.0, py + 104, "Swish 3  -  Bank 2  -  Rim-in 1   (+1 far spot, +1 no preview, +1 hot streak)", GLUT_BITMAP_HELVETICA_12);
        textC(winW / 2.0, py + 82, "5 levels. Beat the defender with a high arc and reach the goal before time runs out.", GLUT_BITMAP_HELVETICA_12);
        double a = 0.55 + 0.45 * fabs(sin(clockT * 3));
        bigText(winW / 2.0, py + 30, 26, "PRESS SPACE TO START", gold, 3.0f, GLUT_STROKE_ROMAN, a);
    } else if (state == ST_PAUSE) {
        const float shade[4] = {0, 0, 0, 0.45f}; roundRect(-10, -10, winW + 20, winH + 20, 1, shade, shade);
        panel(winW / 2.0 - 200, winH / 2.0 - 70, 400, 140, 18);
        bigText(winW / 2.0, winH / 2.0 + 2, 44, "PAUSED", white, 5.0f);
        col(0.85, 0.88, 1.0); textC(winW / 2.0, winH / 2.0 - 45, "Press P to continue", GLUT_BITMAP_HELVETICA_18);
    } else if (state == ST_CLEAR || state == ST_OVER || state == ST_WIN) {
        double pw = 480, ph = 430, px = 40, py = winH / 2.0 - ph / 2 - 20;
        panel(px, py, pw, ph, 18);
        if (state == ST_CLEAR) bigText(px + pw / 2, py + ph - 70, 40, "LEVEL CLEARED", green, 5.0f);
        else if (state == ST_WIN) bigText(px + pw / 2, py + ph - 70, 40, "CHAMPION!", gold, 5.0f);
        else bigText(px + pw / 2, py + ph - 70, 40, "GAME OVER", red, 5.0f);
        const char* lab[6] = {"LEVEL", "SCORE", "BEST", "ACCURACY", "SWISH / BANK / RIM", "BLOCKED / STREAK"};
        char val[6][48];
        snprintf(val[0], 48, "%d / 5", level + 1); snprintf(val[1], 48, "%d", score); snprintf(val[2], 48, "%d", best);
        snprintf(val[3], 48, "%d%%  (%d/%d)", shots ? made * 100 / shots : 0, made, shots);
        snprintf(val[4], 48, "%d / %d / %d", nSwish, nBank, nRim); snprintf(val[5], 48, "%d / %d", nBlock, bestStreak);
        for (int i = 0; i < 6; i++) {
            double y = py + ph - 128 - i * 38;
            const float rt[4] = {1, 1, 1, (i % 2) ? 0.0f : 0.05f}; roundRect(px + 24, y - 12, pw - 48, 34, 8, rt, rt);
            col(0.7, 0.75, 0.9); text(px + 40, y, lab[i], GLUT_BITMAP_HELVETICA_12);
            col(1, 1, 1); text(px + pw - 40 - textW(val[i], GLUT_BITMAP_HELVETICA_18), y - 2, val[i], GLUT_BITMAP_HELVETICA_18);
        }
        if (score >= best && score > 0) bigText(px + pw / 2, py + 72, 22, "NEW BEST SCORE!", gold, 2.5f);
        snprintf(b, sizeof b, "%s", state == ST_CLEAR ? "SPACE - next level      R - restart" : "SPACE / R - play again");
        col(1, 0.85, 0.4); textC(px + pw / 2, py + 28, b, GLUT_BITMAP_HELVETICA_18);
    }
}

// ======================================================================
//  GLUT CALLBACKS
// ======================================================================
// Motion blur by frame feedback: blend the previous (already blurred) frame over this one,
// then keep the result for the next frame. Works with plain OpenGL 1.1 (no shaders/accum buffer).
static void motionBlur() {
    if (blurAmt < 0.02) { blurValid = false; return; }
    if (!blurTex || blurTW < winW || blurTH < winH) {
        blurTW = 1; while (blurTW < winW) blurTW <<= 1;
        blurTH = 1; while (blurTH < winH) blurTH <<= 1;
        if (!blurTex) glGenTextures(1, &blurTex);
        glBindTexture(GL_TEXTURE_2D, blurTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, blurTW, blurTH, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
        blurValid = false;
    }
    glBindTexture(GL_TEXTURE_2D, blurTex);
    if (blurValid) {
        double u = winW / (double)blurTW, v = winH / (double)blurTH;
        glEnable(GL_TEXTURE_2D); glColor4d(1, 1, 1, blurAmt);
        glBegin(GL_QUADS);
        glTexCoord2d(0, 0); glVertex2d(0, 0); glTexCoord2d(u, 0); glVertex2d(winW, 0);
        glTexCoord2d(u, v); glVertex2d(winW, winH); glTexCoord2d(0, v); glVertex2d(0, winH);
        glEnd(); glDisable(GL_TEXTURE_2D);
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, winW, winH);
    blurValid = true;
}
// letterbox bars, vignette and the white flash on a basket
static void drawCinematic() {
    if (barsA > 0.01) {
        double cx = winW / 2.0, cy = winH / 2.0, a = 0.55 * barsA;
        glBegin(GL_TRIANGLE_STRIP);                              // vignette: clear ellipse -> dark corners
        for (int k = 0; k <= 48; k++) {
            double ang = 2 * PI * k / 48, c = cos(ang), s = sin(ang);
            double m = std::min(c != 0 ? fabs(cx / c) : 1e9, s != 0 ? fabs(cy / s) : 1e9) * 1.01;
            glColor4d(0, 0, 0, 0); glVertex2d(cx + c * cx * 0.72, cy + s * cy * 0.72);
            glColor4d(0, 0, 0, a); glVertex2d(cx + c * m, cy + s * m);
        }
        glEnd();
        double bh = winH * 0.075 * barsA;                        // letterbox bars slide in
        glColor4d(0, 0, 0, 1);
        glBegin(GL_QUADS);
        glVertex2d(0, 0); glVertex2d(winW, 0); glVertex2d(winW, bh); glVertex2d(0, bh);
        glVertex2d(0, winH - bh); glVertex2d(winW, winH - bh); glVertex2d(winW, winH); glVertex2d(0, winH);
        glEnd();
    }
    if (timeScale < 0.8 && inFlight) {                          // slow-motion tag
        col(1.0, 0.8, 0.25, (0.8 - timeScale) * 2.0);
        textC(winW / 2.0, winH * 0.075 * barsA + 14, "SLOW MOTION", GLUT_BITMAP_HELVETICA_12);
    }
    if (flashA > 0.01) {
        glColor4d(1, 1, 0.95, flashA);
        glBegin(GL_QUADS); glVertex2d(0, 0); glVertex2d(winW, 0); glVertex2d(winW, winH); glVertex2d(0, winH); glEnd();
    }
}
static void display() {
    glClearColor(0.012f, 0.014f, 0.03f, 1); glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glViewport(0, 0, winW, winH);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    glEnable(GL_LIGHTING); glEnable(GL_LIGHT0); glEnable(GL_LIGHT1); glEnable(GL_LIGHT2);
    GLfloat amb[] = {0.24f, 0.24f, 0.3f, 1}; glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    glEnable(GL_NORMALIZE); glEnable(GL_COLOR_MATERIAL); glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH); glHint(GL_LINE_SMOOTH_HINT, GL_NICEST); glShadeModel(GL_SMOOTH);
    glEnable(GL_MULTISAMPLE);
    GLfloat spec[] = {0.18f, 0.18f, 0.18f, 1}; glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec); glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 35);
    glEnable(GL_FOG); glFogi(GL_FOG_MODE, GL_LINEAR); glFogf(GL_FOG_START, 16.0f); glFogf(GL_FOG_END, 46.0f);
    GLfloat fogc[] = {0.012f, 0.014f, 0.03f, 1}; glFogfv(GL_FOG_COLOR, fogc);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    setupCamera();
    drawWorld();
    // 2D overlay
    glDisable(GL_FOG); glDisable(GL_LIGHTING); glDisable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); gluOrtho2D(0, winW, 0, winH);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    motionBlur();
    drawCinematic();
    drawHUD(); drawOverlay();
    glutSwapBuffers();
}
static void reshape(int w, int h) { winW = std::max(w, 1); winH = std::max(h, 1); blurValid = false; }

static void tick(int) {
    int now = glutGet(GLUT_ELAPSED_TIME);
    double dt = (now - lastMs) / 1000.0; lastMs = now;
    if (dt > 0.05) dt = 0.05;
    frameDt = dt; clockT += dt;
    if (demo) {                                               // --demo: autoplay for screenshots
        demoT += dt;
        if (state == ST_MENU && demoT > 1.0) startGame();
        if (state == ST_PLAY && !inFlight && !replaying && demoT > 2.5 && shots == 0) {
            bool found = false;
            for (int e = 48; e <= 62 && !found; e++) for (int p = 20; p <= 70 && !found; p++) {
                Ball bb = launchBall(0, e, p); Shot f;
                for (int st = 0; st < 3600 && !f.scored && bb.y > 0.1; st++) stepBall(bb, f, DT, 0.0);
                if (f.scored && !f.rim && !f.board) { elev = e; power = p; found = true; }
            }
            shoot();
        }
        if (demoPhase == 0 && shots == 1 && !inFlight && state == ST_PLAY && demoT > 6.0) { demoPhase = 1; startReplay(); }
    }
    update(dt);
    glutPostRedisplay();
    glutTimerFunc(8, tick, 0);
}

static void keyboard(unsigned char k, int, int) {
    switch (k) {
    case 27: exit(0);
    case ' ': case 13:
        if (state == ST_MENU) startGame();
        else if (state == ST_PLAY) { if (replaying) replaying = false; else shoot(); }
        else if (state == ST_CLEAR) { startLevel(level + 1); state = ST_PLAY; }
        else if (state == ST_OVER || state == ST_WIN) startGame();
        break;
    case 'p': case 'P': if (state == ST_PLAY) state = ST_PAUSE; else if (state == ST_PAUSE) state = ST_PLAY; break;
    case 'r': case 'R': startGame(); break;
    case 't': case 'T': previewOn = !previewOn; break;
    case 'c': case 'C': camMode = (camMode + 1) % 3; break;
    case 'm': case 'M': cineOn = !cineOn; break;
    case 'v': case 'V':
        if (state == ST_PLAY) { if (replaying) replaying = false; else if (!inFlight) startReplay(); }
        break;
    case '1': case '2': case '3':
        if (!inFlight && (state == ST_PLAY || state == ST_MENU)) { spot = k - '1'; def.x = spotX() * 0.62 + 0.6; def.z = spotZ() * 0.62; }
        break;
    case 'w': case 'W': kW = true; break;
    case 's': case 'S': kS = true; break;
    }
}
static void keyboardUp(unsigned char k, int, int) { if (k == 'w' || k == 'W') kW = false; if (k == 's' || k == 'S') kS = false; }
static void special(int k, int, int) {
    if (k == GLUT_KEY_UP) kUp = true; else if (k == GLUT_KEY_DOWN) kDown = true;
    else if (k == GLUT_KEY_LEFT) kLeft = true; else if (k == GLUT_KEY_RIGHT) kRight = true;
}
static void specialUp(int k, int, int) {
    if (k == GLUT_KEY_UP) kUp = false; else if (k == GLUT_KEY_DOWN) kDown = false;
    else if (k == GLUT_KEY_LEFT) kLeft = false; else if (k == GLUT_KEY_RIGHT) kRight = false;
}

#ifdef SELFTEST
int main() {   // headless physics check: which elevation/power combinations score
    for (int L = 0; L < 5; L++) for (int sp = 0; sp < 3; sp++) {
        level = L; spot = sp; int cnt = 0, sw = 0, bk = 0, rm = 0; double fe = 0, fp = 0;
        for (int e = 25; e <= 75; e += 1) for (int p = 0; p <= 100; p += 1) {
            Ball b = launchBall(0, e, p); Shot f;
            for (int s = 0; s < 600 * 6 && !f.scored && b.y > 0.1; s++) stepBall(b, f, DT, 0.0);
            if (f.scored) { cnt++; if (f.rim) rm++; else if (f.board) bk++; else sw++; fe = e; fp = p; }
        }
        printf("L%d spot%d: %4d scoring combos (swish %d bank %d rim %d) e.g. elev %.0f power %.0f\n", L + 1, sp + 1, cnt, sw, bk, rm, fe, fp);
    }
    return 0;
}
#else
int main(int argc, char** argv) {
    glutInit(&argc, argv);
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--demo")) demo = true;
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH | GLUT_STENCIL | GLUT_MULTISAMPLE);
    glutInitWindowSize(winW, winH);
    glutCreateWindow("Basketball Shots 3D");
    glutIgnoreKeyRepeat(1);
    quad = gluNewQuadric(); gluQuadricNormals(quad, GLU_SMOOTH);
    ballQuad = gluNewQuadric(); gluQuadricNormals(ballQuad, GLU_SMOOTH); gluQuadricTexture(ballQuad, GL_TRUE);
    srand(12345);
    makeWood(); makeBallTex(); makeCrowd();
    loadBest(); startLevel(0); buildScene();
    glutDisplayFunc(display); glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard); glutKeyboardUpFunc(keyboardUp);
    glutSpecialFunc(special); glutSpecialUpFunc(specialUp);
    lastMs = glutGet(GLUT_ELAPSED_TIME);
    glutTimerFunc(8, tick, 0);
    glutMainLoop();
    return 0;
}
#endif
