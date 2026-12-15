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
static const double WALL_X = 12.0, WALL_ZB = -6.0, WALL_ZF = 16.0;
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
enum State { ST_MENU, ST_PLAY, ST_PAUSE, ST_CLEAR, ST_OVER, ST_WIN };

// ------------------------------------------------------------------ globals
static State state = ST_MENU;
static int level = 0, spot = 0;
static double heading = 0, elev = 50, power = 45;
static bool previewOn = true;
static double timeLeft = 60, hoopT = 0, hoopX = 0;
static int score = 0, levelScore = 0, streak = 0, bestStreak = 0, best = 0;
static int shots = 0, made = 0, nSwish = 0, nBank = 0, nRim = 0, nBlock = 0;
static bool kUp = false, kDown = false, kLeft = false, kRight = false, kW = false, kS = false;
static Ball ball; static Shot shot;
static bool inFlight = false;
static double shotTime = 0, accum = 0;
static int stepCount = 0, lastMs = 0, winW = 1100, winH = 700;
static std::vector<Frame> rec, lastShot;
static bool replaying = false;
static double replayT = 0;
static std::string msg; static double msgTimer = 0; static float msgCol[3] = {1, 1, 1};
static GLuint courtList = 0;
static GLUquadric* quad = nullptr;
static bool demo = false; static double demoT = 0; static int demoPhase = 0;

// net
static const int NN = 12, NR = 6;
static const double NET_SEG = 0.075;
struct NP { double x, y, z, px, py, pz; };
static NP net[NR][NN];

// defender
struct Defender { double x = 0, z = 3, jy = 0, vy = 0, timer = 0; bool air = false, armed = false; };
static Defender def;

// ------------------------------------------------------------------ helpers
static double spotX() { return LV[level].dist[spot] * sin(LV[level].ang[spot] * PI / 180.0); }
static double spotZ() { return LV[level].dist[spot] * cos(LV[level].ang[spot] * PI / 180.0); }

static void setMsg(const std::string& s, float r, float g, float b, double t = 1.6) {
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
        double best = 1e9; int ba = 0; double bs = 1;
        for (int i = 0; i < 3; i++) {
            double l = p[i] - mn[i], r = mx[i] - p[i];
            if (l < best) { best = l; ba = i; bs = -1; }
            if (r < best) { best = r; ba = i; bs = 1; }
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
    // walls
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
static double netRowR(int j) { return RIM_RAD * (1.0 - 0.38 * j / (NR - 1)); }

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
    double top = def.jy + (arms ? 2.35 : 1.95) + BR;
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
    b.x = spotX() + dx * 0.35; b.y = 2.05; b.z = spotZ() + dz * 0.35;
    b.vx = v * cos(e) * dx; b.vy = v * sin(e); b.vz = v * cos(e) * dz;
    b.w = BACKSPIN; b.ax = -dz; b.az = dx; b.ang = 0;
    return b;
}
static void startLevel(int n) {
    level = n; timeLeft = LV[n].time; levelScore = 0; hoopT = 0; hoopX = 0;
    streak = 0; inFlight = false; replaying = false; lastShot.clear(); rec.clear();
    netInit(0); def = Defender(); def.x = spotX() * 0.62 + 0.6; def.z = spotZ() * 0.62;
    msgTimer = 0; accum = 0;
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
}
static void onScore() {
    int pts; std::string name;
    if (shot.rim) { pts = PTS_RIMIN; name = "RIM-IN!"; nRim++; }
    else if (shot.board) { pts = PTS_BANK; name = "BANK SHOT!"; nBank++; }
    else { pts = PTS_SWISH; name = "SWISH!"; nSwish++; }
    if (spot == 2 || LV[level].dist[spot] > 6.0) pts += BONUS_FAR;
    if (!previewOn) pts += BONUS_NOPREVIEW;
    streak++; if (streak > bestStreak) bestStreak = streak;
    if (streak >= 3) pts += 1;
    made++; levelScore += pts; score += pts; if (score > best) best = score;
    char buf[64]; snprintf(buf, sizeof buf, "%s  +%d", name.c_str(), pts);
    setMsg(buf, 1.0f, 0.92f, 0.3f);
}
static void endShot() {
    inFlight = false;
    if (rec.size() > 2) lastShot = rec;
    if (!shot.scored) {
        streak = 0;
        if (shot.blocked) { nBlock++; setMsg("BLOCKED!", 1.0f, 0.4f, 0.3f); } else setMsg("MISS", 1.0f, 0.65f, 0.65f);
    }
    if (levelScore >= LV[level].target) endLevel(true);
}
static void flightStep() {
    stepBall(ball, shot, DT, hoopX);
    int c = netStep(hoopX, &ball);
    if (c > 0) { double k = exp(-4.0 * DT); ball.vx *= k; ball.vz *= k; ball.vy *= exp(-2.0 * DT); }
    defenderBlock(ball, shot);
    shotTime += DT;
    if ((stepCount++ % 10) == 0) { Frame fr = {ball.x, ball.y, ball.z, ball.ang, ball.ax, ball.az, hoopX}; rec.push_back(fr); }
    if (shot.justScored) { shot.justScored = false; onScore(); }
    double sp = sqrt(ball.vx * ball.vx + ball.vy * ball.vy + ball.vz * ball.vz);
    bool resting = ball.y <= BR + 0.01 && sp < 0.4;
    bool landed = shot.scored && ball.y <= BR + 0.01;
    if (shot.floorBounces >= 3 || resting || landed || shotTime > 8.0) endShot();
}
static void update(double dt) {
    if (msgTimer > 0) msgTimer -= dt;
    if (state == ST_PLAY && !inFlight && !replaying) {
        if (kLeft) heading -= 25 * dt;
        if (kRight) heading += 25 * dt;
        if (kUp) elev += 35 * dt;
        if (kDown) elev -= 35 * dt;
        if (kW) power += 40 * dt;
        if (kS) power -= 40 * dt;
        heading = std::max(-25.0, std::min(25.0, heading));
        elev = std::max(15.0, std::min(80.0, elev));
        power = std::max(0.0, std::min(100.0, power));
    }
    if (replaying) {
        replayT += dt * REPLAY_SPEED * 60.0;
        if (replayT >= (double)lastShot.size() + 20) { if (state == ST_PLAY) replaying = false; else replayT = 0; }
        return;
    }
    if (state != ST_PLAY) return;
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
//  DRAWING
// ======================================================================
static void col(double r, double g, double b, double a = 1.0) { glColor4d(r, g, b, a); }
static void box(double cx, double cy, double cz, double sx, double sy, double sz) {
    glPushMatrix(); glTranslated(cx, cy, cz); glScaled(sx, sy, sz); glutSolidCube(1.0); glPopMatrix();
}
static void sphere(double x, double y, double z, double r, int n = 16) {
    glPushMatrix(); glTranslated(x, y, z); glutSolidSphere(r, n, n / 2 + 2); glPopMatrix();
}
static void limb(double x1, double y1, double z1, double x2, double y2, double z2, double r) {
    double dx = x2 - x1, dy = y2 - y1, dz = z2 - z1, len = sqrt(dx * dx + dy * dy + dz * dz);
    if (len < 1e-6) return;
    glPushMatrix(); glTranslated(x1, y1, z1);
    if (fabs(dx) + fabs(dy) < 1e-9) { if (dz < 0) glRotated(180, 1, 0, 0); }
    else glRotated(acos(dz / len) * 180.0 / PI, -dy, dx, 0);
    gluCylinder(quad, r, r, len, 12, 1);
    glPopMatrix();
    sphere(x1, y1, z1, r, 10); sphere(x2, y2, z2, r, 10);
}
static void floorQuad(double x1, double z1, double x2, double z2, double y = 0.0) {
    glBegin(GL_QUADS); glNormal3d(0, 1, 0);
    glVertex3d(x1, y, z2); glVertex3d(x2, y, z2); glVertex3d(x2, y, z1); glVertex3d(x1, y, z1); glEnd();
}
static void stripe(double x1, double z1, double x2, double z2, double w) {   // painted line on the floor
    double dx = x2 - x1, dz = z2 - z1, l = sqrt(dx * dx + dz * dz);
    if (l < 1e-9) return;
    double nx = -dz / l * w / 2, nz = dx / l * w / 2;
    glBegin(GL_QUADS); glNormal3d(0, 1, 0);
    glVertex3d(x1 - nx, 0.004, z1 - nz); glVertex3d(x1 + nx, 0.004, z1 + nz);
    glVertex3d(x2 + nx, 0.004, z2 + nz); glVertex3d(x2 - nx, 0.004, z2 - nz); glEnd();
}
static void arcStripe(double cx, double cz, double r, double a0, double a1, double w, int n = 48) {
    for (int i = 0; i < n; i++) {
        double t0 = a0 + (a1 - a0) * i / n, t1 = a0 + (a1 - a0) * (i + 1) / n;
        stripe(cx + r * cos(t0), cz + r * sin(t0), cx + r * cos(t1), cz + r * sin(t1), w);
    }
}

static void buildCourt() {
    courtList = glGenLists(1);
    glNewList(courtList, GL_COMPILE);
    // surrounding floor
    col(0.10, 0.09, 0.11); floorQuad(-WALL_X, WALL_ZB, WALL_X, WALL_ZF, -0.003);
    // hardwood planks, tiled in 1 m pieces so the lighting looks right
    const double HX = 7.5, Z0 = -1.575, Z1 = 14.0;
    int np = (int)(2 * HX / 0.25);
    for (int i = 0; i < np; i++) {
        double x0 = -HX + i * 0.25, x1 = x0 + 0.25;
        double s = 0.93 + 0.07 * sin(i * 12.9898) ; double r = 0.62 * s, g = 0.42 * s, b = 0.22 * s;
        col(r, g, b);
        for (double z = Z0; z < Z1; z += 1.0) floorQuad(x0, z, x1, std::min(z + 1.0, Z1));
    }
    // painted key
    col(0.13, 0.27, 0.62);
    for (double z = Z0; z < 4.225; z += 1.0) { floorQuad(-2.45, z, 2.45, std::min(z + 1.0, 4.225), 0.002); }
    col(0.95, 0.95, 0.95);
    const double W = 0.06;
    stripe(-HX, Z0, HX, Z0, W);                        // baseline
    stripe(-HX, Z0, -HX, Z1, W); stripe(HX, Z0, HX, Z1, W);   // side lines
    stripe(-HX, Z1, HX, Z1, W);
    stripe(-2.45, Z0, -2.45, 4.225, W); stripe(2.45, Z0, 2.45, 4.225, W);   // key
    stripe(-2.45, 4.225, 2.45, 4.225, W);
    arcStripe(0, 4.225, 1.8, 0, PI, W);                // free throw circle (outer half)
    arcStripe(0, 4.225, 1.8, PI, 2 * PI, W, 24);
    double a = acos(6.6 / 6.75);                       // three point line
    stripe(-6.6, Z0, -6.6, 6.75 * sin(a), W); stripe(6.6, Z0, 6.6, 6.75 * sin(a), W);
    arcStripe(0, 0, 6.75, a, PI - a, W, 90);
    arcStripe(0, 0, 0.6, 0, 2 * PI, W, 24);            // restricted area
    // centre logo ring
    col(0.95, 0.5, 0.1); arcStripe(0, 12.0, 1.8, 0, 2 * PI, 0.12, 48);

    // walls
    col(0.08, 0.10, 0.22);
    glBegin(GL_QUADS);
    glNormal3d(0, 0, 1); glVertex3d(-WALL_X, 0, WALL_ZB); glVertex3d(WALL_X, 0, WALL_ZB); glVertex3d(WALL_X, 9, WALL_ZB); glVertex3d(-WALL_X, 9, WALL_ZB);
    glNormal3d(0, 0, -1); glVertex3d(-WALL_X, 0, WALL_ZF); glVertex3d(-WALL_X, 9, WALL_ZF); glVertex3d(WALL_X, 9, WALL_ZF); glVertex3d(WALL_X, 0, WALL_ZF);
    glNormal3d(1, 0, 0); glVertex3d(-WALL_X, 0, WALL_ZB); glVertex3d(-WALL_X, 9, WALL_ZB); glVertex3d(-WALL_X, 9, WALL_ZF); glVertex3d(-WALL_X, 0, WALL_ZF);
    glNormal3d(-1, 0, 0); glVertex3d(WALL_X, 0, WALL_ZB); glVertex3d(WALL_X, 0, WALL_ZF); glVertex3d(WALL_X, 9, WALL_ZF); glVertex3d(WALL_X, 9, WALL_ZB);
    glEnd();
    col(0.95, 0.5, 0.1);                                // orange stripes on the walls
    box(0, 1.3, WALL_ZB + 0.02, 24, 0.35, 0.04); box(0, 7.5, WALL_ZB + 0.02, 24, 0.2, 0.04);
    box(-WALL_X + 0.02, 7.5, 5, 0.04, 0.2, 22); box(WALL_X - 0.02, 7.5, 5, 0.04, 0.2, 22);
    // bleachers with a crowd
    srand(7);
    for (int side = -1; side <= 1; side += 2)
        for (int r = 0; r < 6; r++) {
            double x = side * (9.0 + r * 0.45), h = 0.45 + 0.45 * r;
            col(0.22 + 0.03 * (r % 2), 0.24, 0.32);
            box(x, h / 2, 4.5, 0.45, h, 17.0);
            for (double z = -3.5; z <= 12.5; z += 0.62) {
                if (rand() % 6 == 0) continue;
                double cr = 0.3 + 0.7 * (rand() % 100) / 100.0, cg = 0.2 + 0.6 * (rand() % 100) / 100.0, cb = 0.2 + 0.7 * (rand() % 100) / 100.0;
                col(cr, cg, cb); box(x, h + 0.28, z, 0.28, 0.4, 0.3);
                col(0.9, 0.72, 0.58); sphere(x, h + 0.6, z, 0.14, 8);
            }
        }
    glEndList();
}

static void ballRender() {                                  // unit orientation already applied
    col(0.93, 0.45, 0.10); glutSolidSphere(BR, 28, 18);
    glDisable(GL_LIGHTING); glLineWidth(2.0f); col(0.05, 0.05, 0.05);
    double R = BR * 1.004;
    for (int k = 0; k < 3; k++) {                           // two great circles + equator
        glBegin(GL_LINE_LOOP);
        for (int i = 0; i < 40; i++) {
            double t = 2 * PI * i / 40, c = cos(t) * R, s = sin(t) * R;
            if (k == 0) glVertex3d(c, s, 0); else if (k == 1) glVertex3d(0, c, s); else glVertex3d(c, 0, s);
        }
        glEnd();
    }
    for (int sgn = -1; sgn <= 1; sgn += 2) {                // curved side seams
        double off = sgn * 0.5 * BR, rr = sqrt(R * R - off * off);
        glBegin(GL_LINE_LOOP);
        for (int i = 0; i < 40; i++) { double t = 2 * PI * i / 40; glVertex3d(off, rr * cos(t), rr * sin(t)); }
        glEnd();
    }
    glLineWidth(1.0f); glEnable(GL_LIGHTING);
}
static void drawBall(double x, double y, double z, double ang, double ax, double az) {
    glPushMatrix(); glTranslated(x, y, z);
    glRotated(ang * 180.0 / PI, ax, 0, az);
    ballRender(); glPopMatrix();
}

static void drawFigure(double x, double z, double yaw, double jy, const float jc[3], const float sc[3], int mode, double elDeg) {
    glPushMatrix(); glTranslated(x, jy, z); glRotated(yaw, 0, 1, 0);
    col(0.95, 0.95, 0.95); box(-0.1, 0.04, -0.05, 0.12, 0.08, 0.28); box(0.1, 0.04, -0.05, 0.12, 0.08, 0.28);   // shoes
    col(0.86, 0.66, 0.50); limb(-0.1, 0.08, 0, -0.1, 0.62, 0, 0.055); limb(0.1, 0.08, 0, 0.1, 0.62, 0, 0.055);
    col(sc[0], sc[1], sc[2]); box(0, 0.78, 0, 0.38, 0.3, 0.24);                                                   // shorts
    col(jc[0], jc[1], jc[2]); box(0, 1.14, 0, 0.40, 0.46, 0.22);                                                  // jersey
    col(0.86, 0.66, 0.50); sphere(0, 1.5, 0, 0.115, 16);
    col(0.1, 0.07, 0.05); glPushMatrix(); glTranslated(0, 1.54, 0.02); glScaled(1, 0.7, 1); glutSolidSphere(0.12, 12, 8); glPopMatrix();
    col(0.86, 0.66, 0.50);
    double e = elDeg * PI / 180.0;
    for (int s = -1; s <= 1; s += 2) {
        double sx = s * 0.23, sy = 1.32;
        if (mode == 0) limb(sx, sy, 0, s * 0.27, 0.85, 0, 0.045);
        else if (mode == 1) limb(sx, sy, 0, s * 0.1, 1.4 + 0.5 * sin(e), -0.5 * cos(e), 0.045);
        else limb(sx, sy, 0, s * 0.22, 2.05, -0.12, 0.045);
    }
    glPopMatrix();
}

static void blobShadow(double x, double z, double r, double a) {
    glPushMatrix(); glTranslated(x, 0.006, z); glScaled(r, 1, r);
    glBegin(GL_TRIANGLE_FAN); col(0, 0, 0, a); glVertex3d(0, 0, 0);
    col(0, 0, 0, 0);
    for (int i = 0; i <= 20; i++) glVertex3d(cos(2 * PI * i / 20), 0, sin(2 * PI * i / 20));
    glEnd(); glPopMatrix();
}

static void drawHoop(double hx) {
    // support pole, padded base and arm
    col(0.30, 0.32, 0.36); box(0, 1.7, -1.35, 0.14, 3.4, 0.14);
    col(0.75, 0.1, 0.1); box(0, 0.55, -1.35, 0.5, 1.1, 0.5);
    col(0.30, 0.32, 0.36); box(hx * 0.5, 3.45, -0.9, std::max(0.14, fabs(hx) + 0.14), 0.12, 0.12);
    box(hx, 3.45, -0.66, 0.12, 0.12, 0.5);
    // backboard (glass look) + frame + target square
    glPushMatrix(); glTranslated(hx, RIM_H + (BOARD_TOP - BOARD_BOT) / 2, BOARD_Z - BOARD_T / 2);
    glScaled(2 * BOARD_HW, BOARD_TOP + BOARD_BOT, BOARD_T);
    col(0.82, 0.9, 0.97, 0.78); glutSolidCube(1.0); glPopMatrix();
    glDisable(GL_LIGHTING); glLineWidth(2.5f); col(0.95, 0.95, 0.95);
    double bz = BOARD_Z + 0.003, x0 = hx - BOARD_HW, x1 = hx + BOARD_HW, y0 = RIM_H - BOARD_BOT, y1 = RIM_H + BOARD_TOP;
    glBegin(GL_LINE_LOOP); glVertex3d(x0, y0, bz); glVertex3d(x1, y0, bz); glVertex3d(x1, y1, bz); glVertex3d(x0, y1, bz); glEnd();
    col(0.9, 0.15, 0.1); glLineWidth(3.0f);
    glBegin(GL_LINE_LOOP); glVertex3d(hx - 0.295, RIM_H, bz); glVertex3d(hx + 0.295, RIM_H, bz); glVertex3d(hx + 0.295, RIM_H + 0.45, bz); glVertex3d(hx - 0.295, RIM_H + 0.45, bz); glEnd();
    glLineWidth(1.0f); glEnable(GL_LIGHTING);
    // rim: torus lying flat, plus the bracket to the board
    col(1.0, 0.42, 0.05);
    glPushMatrix(); glTranslated(hx, RIM_H, 0); glRotated(90, 1, 0, 0); glutSolidTorus(TUBE, RIM_RAD, 12, 40); glPopMatrix();
    box(hx, RIM_H, (BOARD_Z - RIM_RAD) / 2.0, 0.06, 0.025, -BOARD_Z - RIM_RAD);
}

static void drawNet(double dx) {
    glDisable(GL_LIGHTING); glLineWidth(1.4f); col(0.97, 0.97, 0.97);
    glPushMatrix(); glTranslated(dx, 0, 0);
    for (int j = 0; j < NR; j++) {
        glBegin(GL_LINE_LOOP); for (int i = 0; i < NN; i++) glVertex3d(net[j][i].x, net[j][i].y, net[j][i].z); glEnd();
    }
    glBegin(GL_LINES);
    for (int j = 0; j + 1 < NR; j++)
        for (int i = 0; i < NN; i++) {
            int k = (i + 1) % NN;
            glVertex3d(net[j][i].x, net[j][i].y, net[j][i].z);
            glVertex3d(net[j + 1][(j % 2) ? k : i].x, net[j + 1][(j % 2) ? k : i].y, net[j + 1][(j % 2) ? k : i].z);
            glVertex3d(net[j][i].x, net[j][i].y, net[j][i].z);
            glVertex3d(net[j + 1][(j % 2) ? i : k].x, net[j + 1][(j % 2) ? i : k].y, net[j + 1][(j % 2) ? i : k].z);
        }
    glEnd();
    glPopMatrix(); glLineWidth(1.0f); glEnable(GL_LIGHTING);
}

static void drawPreview() {
    double s = (LV[level].dist[spot] - 3.0) / 4.4;           // error grows with distance
    double eh = 3.0 * s * sin(heading * 0.8 + elev * 0.3 + power * 0.1);
    double ee = 4.0 * s * sin(elev * 0.9 + power * 0.37);
    double ep = 6.0 * s * cos(elev * 0.5 + power * 0.61 + heading);
    Ball b = launchBall(heading + eh, elev + ee, std::max(0.0, std::min(100.0, power + ep)));
    Shot f; int steps = (int)(PREVIEW_TIME / DT), every = 36;
    glDisable(GL_LIGHTING);
    for (int st = 1; st <= steps; st++) {
        stepBall(b, f, DT, hoopX);
        if (st % every == 0) {
            double a = 1.0 - (double)st / steps * 0.65;
            col(1.0, 1.0, 1.0, a);
            glPushMatrix(); glTranslated(b.x, b.y, b.z); glutSolidSphere(0.035, 8, 6); glPopMatrix();
        }
    }
    glEnable(GL_LIGHTING);
}

static void drawSpots() {
    for (int i = 0; i < 3; i++) {
        double x = LV[level].dist[i] * sin(LV[level].ang[i] * PI / 180.0), z = LV[level].dist[i] * cos(LV[level].ang[i] * PI / 180.0);
        glDisable(GL_LIGHTING);
        if (i == spot) col(1.0, 0.9, 0.2, 0.95); else col(1, 1, 1, 0.55);
        glBegin(GL_TRIANGLE_FAN); glVertex3d(x, 0.012, z);
        for (int k = 0; k <= 24; k++) glVertex3d(x + 0.32 * cos(2 * PI * k / 24), 0.012, z + 0.32 * sin(2 * PI * k / 24));
        glEnd();
        col(0.05, 0.05, 0.1); char b[4]; snprintf(b, sizeof b, "%d", i + 1);
        glRasterPos3d(x - 0.04, 0.02, z + 0.06); glutBitmapCharacter(GLUT_BITMAP_HELVETICA_18, b[0]);
        glEnable(GL_LIGHTING);
    }
}

static void setupCamera() {
    double aspect = winW / (double)winH, fov = 52;
    double ex, ey, ez, tx, ty, tz;
    bool rp = replaying && !lastShot.empty();
    if (state == ST_MENU) {
        double t = glutGet(GLUT_ELAPSED_TIME) / 1000.0, a = 0.55 * sin(0.25 * t);
        ex = 9.5 * sin(a); ey = 3.4 + 0.5 * sin(0.4 * t); ez = 9.5 * cos(a); tx = 0; ty = 2.4; tz = 0;
    } else if (rp) {
        const Frame& s = lastShot[0];
        double dx = -s.x, dz = -s.z, l = sqrt(dx * dx + dz * dz); dx /= l; dz /= l;
        double mx = s.x * 0.5, mz = s.z * 0.5, off = l * 0.9 + 2.5; fov = 46;
        ex = mx + (-dz) * off; ez = mz + dx * off; ey = 2.2; tx = mx; ty = 2.5; tz = mz;
    } else {
        double dx, dz; aimDir(heading * 0.7, dx, dz);
        ex = spotX() - dx * 3.6; ez = spotZ() - dz * 3.6; ey = 3.9;
        tx = ex + dx * 8.0; ty = 1.7; tz = ez + dz * 8.0;
    }
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); gluPerspective(fov, aspect, 0.1, 80.0);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity(); gluLookAt(ex, ey, ez, tx, ty, tz, 0, 1, 0);
}

static void drawWorld() {
    GLfloat l0p[] = {0.0f, 10.0f, 5.0f, 1.0f}, l0d[] = {0.85f, 0.8f, 0.72f, 1}, l0a[] = {0.34f, 0.34f, 0.40f, 1}, l0s[] = {0.35f, 0.35f, 0.35f, 1};
    GLfloat l1p[] = {-3.0f, 6.0f, 14.0f, 1.0f}, l1d[] = {0.45f, 0.5f, 0.6f, 1};
    glLightfv(GL_LIGHT0, GL_POSITION, l0p); glLightfv(GL_LIGHT0, GL_DIFFUSE, l0d); glLightfv(GL_LIGHT0, GL_AMBIENT, l0a); glLightfv(GL_LIGHT0, GL_SPECULAR, l0s);
    glLightfv(GL_LIGHT1, GL_POSITION, l1p); glLightfv(GL_LIGHT1, GL_DIFFUSE, l1d);
    glCallList(courtList);
    drawSpots();

    bool rp = replaying && !lastShot.empty();
    int ri = rp ? std::min((int)replayT, (int)lastShot.size() - 1) : 0;
    double hx = rp ? lastShot[ri].hx : hoopX;
    drawHoop(hx);

    // players
    double dx, dz; aimDir(heading, dx, dz);
    double yaw = atan2(-dx, -dz) * 180.0 / PI;
    static const float blue[3] = {0.15f, 0.4f, 0.9f}, navy[3] = {0.08f, 0.1f, 0.3f}, red[3] = {0.85f, 0.15f, 0.15f}, dred[3] = {0.35f, 0.05f, 0.05f};
    int pmode = (!inFlight && state != ST_OVER) ? 1 : 0;
    if (inFlight) pmode = 2;
    drawFigure(spotX(), spotZ(), yaw, 0, blue, navy, pmode, elev);
    double ddx = -def.x + 0, ddz = -def.z + 0;
    double dyaw = atan2(spotX() - def.x, spotZ() - def.z) * 180.0 / PI + 180.0;
    (void)ddx; (void)ddz;
    drawFigure(def.x, def.z, dyaw, def.jy, red, dred, (def.armed || def.air) ? 2 : 0, 0);

    // ball
    double bx = 0, by = 0, bz = 0, ba = 0, bax = 0, baz = 1; bool show = true;
    if (rp) { bx = lastShot[ri].x; by = lastShot[ri].y; bz = lastShot[ri].z; ba = lastShot[ri].ang; bax = lastShot[ri].ax; baz = lastShot[ri].az; }
    else if (inFlight) { bx = ball.x; by = ball.y; bz = ball.z; ba = ball.ang; bax = ball.ax; baz = ball.az; }
    else if (state == ST_PLAY || state == ST_PAUSE || state == ST_MENU) {
        double e = elev * PI / 180.0, hxx = spotX(), hzz = spotZ();
        bx = hxx + dx * (0.5 * cos(e)) ; bz = hzz + dz * (0.5 * cos(e)); by = 1.4 + 0.5 * sin(e) + 0.1;
        bax = 0; baz = 1; ba = 0;
    } else show = false;

    // shadows
    glDisable(GL_LIGHTING); glDepthMask(GL_FALSE);
    blobShadow(spotX(), spotZ(), 0.5, 0.45); blobShadow(def.x, def.z, 0.5, 0.4);
    if (show) blobShadow(bx, bz, 0.16 + 0.04 * std::min(by, 4.0), std::max(0.15, 0.55 - by * 0.1));
    glDepthMask(GL_TRUE); glEnable(GL_LIGHTING);

    if (show) drawBall(bx, by, bz, ba, bax, baz);
    if (rp) {                                                 // trail of recorded positions
        glDisable(GL_LIGHTING); col(1.0, 0.9, 0.3, 0.8);
        for (int i = 0; i <= ri; i += 2) { glPushMatrix(); glTranslated(lastShot[i].x, lastShot[i].y, lastShot[i].z); glutSolidSphere(0.025, 6, 4); glPopMatrix(); }
        glEnable(GL_LIGHTING);
    }
    drawNet(rp ? lastShot[ri].hx - hoopX : 0.0);
    if (previewOn && state == ST_PLAY && !inFlight && !rp) drawPreview();
    if (state == ST_PLAY && !inFlight && !rp) {               // aim line on the floor
        glDisable(GL_LIGHTING); col(1.0, 0.9, 0.2, 0.5); glLineWidth(2.0f);
        glBegin(GL_LINES); glVertex3d(spotX(), 0.02, spotZ()); glVertex3d(spotX() + dx * 1.6, 0.02, spotZ() + dz * 1.6); glEnd();
        glLineWidth(1.0f); glEnable(GL_LIGHTING);
    }
}

// ---- HUD (pixel coordinates) ---------------------------------------------------
static void fillRect(double x, double y, double w, double h) {
    glBegin(GL_QUADS); glVertex2d(x, y); glVertex2d(x + w, y); glVertex2d(x + w, y + h); glVertex2d(x, y + h); glEnd();
}
static void rectLine(double x, double y, double w, double h) {
    glBegin(GL_LINE_LOOP); glVertex2d(x, y); glVertex2d(x + w, y); glVertex2d(x + w, y + h); glVertex2d(x, y + h); glEnd();
}
static void text(double x, double y, const std::string& s, void* font = GLUT_BITMAP_HELVETICA_12) {
    glRasterPos2d(x, y); for (char c : s) glutBitmapCharacter(font, c);
}
static int textW(const std::string& s, void* font) { int w = 0; for (char c : s) w += glutBitmapWidth(font, c); return w; }
static void textC(double cx, double y, const std::string& s, void* font = GLUT_BITMAP_HELVETICA_18) { text(cx - textW(s, font) / 2.0, y, s, font); }
static void panel(double x, double y, double w, double h) {
    col(0.02, 0.03, 0.08, 0.82); fillRect(x, y, w, h);
    col(1.0, 0.55, 0.15, 1); glLineWidth(2); rectLine(x, y, w, h); glLineWidth(1);
}

static void drawHUD() {
    char b[160];
    col(0.04, 0.06, 0.16, 0.85); fillRect(0, winH - 58, winW, 58);
    col(1.0, 0.55, 0.15); fillRect(0, winH - 60, winW, 3);
    col(1, 1, 1);
    snprintf(b, sizeof b, "SCORE  %d", score); text(18, winH - 26, b, GLUT_BITMAP_TIMES_ROMAN_24);
    snprintf(b, sizeof b, "Goal %d / %d", levelScore, LV[level].target); text(20, winH - 47, b);
    int tl = (int)ceil(std::max(0.0, timeLeft));
    if (timeLeft < 10 && state == ST_PLAY) col(1, 0.4, 0.4);
    snprintf(b, sizeof b, "%02d", tl); textC(winW / 2.0, winH - 30, b, GLUT_BITMAP_TIMES_ROMAN_24);
    col(0.8, 0.85, 1); textC(winW / 2.0, winH - 49, "TIME", GLUT_BITMAP_HELVETICA_12);
    col(1, 1, 1);
    snprintf(b, sizeof b, "LEVEL %d / 5", level + 1); text(winW - 330, winH - 26, b, GLUT_BITMAP_HELVETICA_18);
    snprintf(b, sizeof b, "STREAK %d     BEST %d", streak, best); text(winW - 330, winH - 47, b);
    snprintf(b, sizeof b, "Shots %d  Made %d", shots, made); text(winW - 150, winH - 47, b);

    // aim panel (bottom left)
    col(0.04, 0.06, 0.16, 0.8); fillRect(14, 36, 250, 96);
    col(1.0, 0.55, 0.15); rectLine(14, 36, 250, 96); col(1, 1, 1);
    snprintf(b, sizeof b, "HEADING    %+.0f deg", heading); text(28, 110, b, GLUT_BITMAP_HELVETICA_18);
    snprintf(b, sizeof b, "ELEVATION  %.0f deg", elev); text(28, 84, b, GLUT_BITMAP_HELVETICA_18);
    snprintf(b, sizeof b, "SPOT %d   %.1f m   PREVIEW %s", spot + 1, LV[level].dist[spot], previewOn ? "ON" : "OFF +1");
    text(28, 52, b);

    // power meter (right side)
    double mx = winW - 60, my = 150, mh = 260, mw = 26;
    col(0.04, 0.06, 0.16, 0.8); fillRect(mx - 16, my - 36, mw + 32, mh + 76);
    col(1.0, 0.55, 0.15); rectLine(mx - 16, my - 36, mw + 32, mh + 76);
    col(0.15, 0.16, 0.22); fillRect(mx, my, mw, mh);
    glBegin(GL_QUADS);
    double fh = mh * power / 100.0;
    col(0.2, 0.9, 0.3); glVertex2d(mx, my); glVertex2d(mx + mw, my);
    col(1.0 * (power / 100.0) + 0.2, 0.9 - 0.7 * power / 100.0, 0.2); glVertex2d(mx + mw, my + fh); glVertex2d(mx, my + fh);
    glEnd();
    col(1, 1, 1); rectLine(mx, my, mw, mh);
    textC(mx + mw / 2, my + mh + 14, "POWER", GLUT_BITMAP_HELVETICA_12);
    snprintf(b, sizeof b, "%d%%", (int)(power + 0.5)); textC(mx + mw / 2, my - 22, b, GLUT_BITMAP_HELVETICA_18);

    col(1, 1, 1, 0.9);
    textC(winW / 2.0, 12, "LEFT/RIGHT heading   UP/DOWN elevation   W/S power   SPACE shoot   1-3 spot   T preview   V replay   P pause   R restart");

    if (msgTimer > 0 && state == ST_PLAY) {
        double a = std::min(1.0, msgTimer / 0.5);
        col(0, 0, 0, 0.7 * a); textC(winW / 2.0 + 2, winH * 0.62 - 2, msg, GLUT_BITMAP_TIMES_ROMAN_24);
        col(msgCol[0], msgCol[1], msgCol[2], a); textC(winW / 2.0, winH * 0.62, msg, GLUT_BITMAP_TIMES_ROMAN_24);
    }
    if (replaying) { col(1, 0.3, 0.3); textC(winW / 2.0, winH - 90, "SLOW-MOTION REPLAY", GLUT_BITMAP_HELVETICA_18); }
}

static void drawOverlay() {
    char b[160];
    double pw = 560, ph = 380, px = winW / 2.0 - pw / 2, py = winH / 2.0 - ph / 2;
    if (state == ST_MENU) {
        panel(px, py, pw, ph);
        col(1.0, 0.65, 0.2); textC(winW / 2.0, py + ph - 48, "BASKETBALL SHOTS 3D", GLUT_BITMAP_TIMES_ROMAN_24);
        col(1, 1, 1);
        const char* l[] = {"Aim with two angles: heading (around Y) and elevation (around X),",
                           "set the power, then shoot the ball through the hoop.",
                           "LEFT / RIGHT - heading        UP / DOWN - elevation",
                           "W / S - power                SPACE - shoot",
                           "1 / 2 / 3 - shooting spot (far spots give a bonus)",
                           "T - trajectory preview (off = bonus)     V - replay",
                           "P - pause        R - restart        ESC - quit",
                           "Swish = 3, bank shot = 2, rim-in = 1  (+ bonuses)",
                           "Watch the defender - a higher arc beats a block.",
                           "5 levels: reach the goal before the clock runs out."};
        for (int i = 0; i < 10; i++) text(px + 36, py + ph - 90 - i * 24, l[i], GLUT_BITMAP_HELVETICA_12);
        col(1, 0.95, 0.3); textC(winW / 2.0, py + 22, "Press SPACE to start", GLUT_BITMAP_HELVETICA_18);
    } else if (state == ST_PAUSE) {
        panel(winW / 2.0 - 200, winH / 2.0 - 50, 400, 100);
        col(1, 1, 1); textC(winW / 2.0, winH / 2.0 + 10, "PAUSED", GLUT_BITMAP_TIMES_ROMAN_24);
        textC(winW / 2.0, winH / 2.0 - 25, "Press P to continue");
    } else if (state == ST_CLEAR || state == ST_OVER || state == ST_WIN) {
        px = 40; py = winH / 2.0 - ph / 2; pw = 480;
        panel(px, py, pw, ph);
        if (state == ST_CLEAR) { col(0.4, 1, 0.4); textC(px + pw / 2, py + ph - 48, "LEVEL CLEARED!", GLUT_BITMAP_TIMES_ROMAN_24); }
        else if (state == ST_WIN) { col(1, 0.85, 0.2); textC(px + pw / 2, py + ph - 48, "YOU WIN! ALL 5 LEVELS", GLUT_BITMAP_TIMES_ROMAN_24); }
        else { col(1, 0.4, 0.4); textC(px + pw / 2, py + ph - 48, "GAME OVER", GLUT_BITMAP_TIMES_ROMAN_24); }
        col(1, 1, 1);
        int y = (int)(py + ph - 95);
        snprintf(b, sizeof b, "Level reached: %d / 5", level + 1); text(px + 40, y, b, GLUT_BITMAP_HELVETICA_18); y -= 30;
        snprintf(b, sizeof b, "Score: %d      Best: %d", score, best); text(px + 40, y, b, GLUT_BITMAP_HELVETICA_18); y -= 30;
        snprintf(b, sizeof b, "Shots: %d   Made: %d   Accuracy: %d%%", shots, made, shots ? made * 100 / shots : 0); text(px + 40, y, b, GLUT_BITMAP_HELVETICA_18); y -= 30;
        snprintf(b, sizeof b, "Swish: %d   Bank: %d   Rim-in: %d", nSwish, nBank, nRim); text(px + 40, y, b, GLUT_BITMAP_HELVETICA_18); y -= 30;
        snprintf(b, sizeof b, "Blocked: %d   Best streak: %d", nBlock, bestStreak); text(px + 40, y, b, GLUT_BITMAP_HELVETICA_18); y -= 30;
        if (score >= best && score > 0) { col(1, 0.9, 0.3); text(px + 40, y, "NEW BEST SCORE!", GLUT_BITMAP_HELVETICA_18); }
        col(1, 0.95, 0.3); textC(px + pw / 2, py + 24, state == ST_CLEAR ? "SPACE - next level      R - restart" : "SPACE / R - play again");
    }
}

// ======================================================================
//  GLUT CALLBACKS
// ======================================================================
static void display() {
    glClearColor(0.03, 0.04, 0.08, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glViewport(0, 0, winW, winH);
    glEnable(GL_DEPTH_TEST); glEnable(GL_LIGHTING); glEnable(GL_LIGHT0); glEnable(GL_LIGHT1);
    glEnable(GL_NORMALIZE); glEnable(GL_COLOR_MATERIAL); glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH); glShadeModel(GL_SMOOTH);
    GLfloat spec[] = {0.18f, 0.18f, 0.18f, 1}; glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec); glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 35);
    setupCamera();
    drawWorld();
    // 2D overlay
    glDisable(GL_LIGHTING); glDisable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); gluOrtho2D(0, winW, 0, winH);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    drawHUD(); drawOverlay();
    glutSwapBuffers();
}
static void reshape(int w, int h) { winW = std::max(w, 1); winH = std::max(h, 1); }

static void tick(int) {
    int now = glutGet(GLUT_ELAPSED_TIME);
    double dt = (now - lastMs) / 1000.0; lastMs = now;
    if (dt > 0.05) dt = 0.05;
    if (demo) {                                               // --demo: autoplay for screenshots
        demoT += dt;
        if (state == ST_MENU && demoT > 1.0) startGame();
        if (state == ST_PLAY && !inFlight && !replaying && demoT > 2.5 && shots == 0) {
            bool found = false;
            for (int e = 48; e <= 62 && !found; e++) for (int p = 20; p <= 70 && !found; p++) {
                Ball b = launchBall(0, e, p); Shot f;
                for (int st = 0; st < 3600 && !f.scored && b.y > 0.1; st++) stepBall(b, f, DT, 0.0);
                if (f.scored && !f.rim && !f.board) { elev = e; power = p; found = true; }
            }
            shoot();
        }
        if (demoPhase == 0 && shots == 1 && !inFlight && state == ST_PLAY) { demoPhase = 1; startReplay(); }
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
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH | GLUT_MULTISAMPLE);
    glutInitWindowSize(winW, winH);
    glutCreateWindow("Basketball Shots 3D");
    glutIgnoreKeyRepeat(1);
    quad = gluNewQuadric();
    loadBest(); startLevel(0); buildCourt();
    glutDisplayFunc(display); glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard); glutKeyboardUpFunc(keyboardUp);
    glutSpecialFunc(special); glutSpecialUpFunc(specialUp);
    lastMs = glutGet(GLUT_ELAPSED_TIME);
    glutTimerFunc(8, tick, 0);
    glutMainLoop();
    return 0;
}
#endif
