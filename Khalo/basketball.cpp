// ============================================================================
//  BASKETBALL SHOTS  -  C++ / OpenGL (GLUT) college project
//
//  Controls:  UP/DOWN = angle   LEFT/RIGHT = power   SPACE = shoot
//             1/2/3 = shooting spot   T = trajectory preview on/off (bonus pts)
//             V = slow-motion replay of last shot   P = pause   R = restart
//             ESC = quit
//
//  Features: fixed time-step physics (gravity, air drag, Magnus/backspin,
//  floor bounce, energy loss), rim = two circles + backboard = rectangle with
//  swept (continuous) collision, Verlet spring-mass net, swish/bank/rim-in
//  classification, 1.5 s trajectory preview, AI defender, 5 levels with a
//  moving hoop and 3 shooting spots, slow-motion replay, best score saving.
//
//  Graphics: school gym (light block wall, windows with sun beams, banners,
//  bleachers with fans), glossy hardwood with reflections, outlined cartoon
//  athletes posed with 2-bone IK and a jump-shot animation, shaded ball,
//  confetti and a scoreboard HUD.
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
static const int    W = 800, H = 600;           // logical world size (pixels)
static const double PI = 3.14159265358979323846;
static const double FLOOR_Y = 110.0;            // top of the floor
static const double G = 900.0;                  // gravity (px/s^2)
static const double BALL_R = 11.0;
static const double RIM_R = 3.5;                // radius of each rim circle
static const double RIM_W = 46.0;               // distance between rim circle centres
static const double DT = 1.0 / 240.0;           // fixed physics step
static const double DRAG = 0.00012;             // air drag  a = -DRAG*|v|*v
static const double MAGNUS = 0.045;             // Magnus lift  a = MAGNUS * (w x v)
static const double BACKSPIN = 7.0;             // initial backspin (rad/s)
static const double PREVIEW_TIME = 1.5;         // seconds shown by the preview
static const double REPLAY_SPEED = 0.25;        // slow motion factor
static const double REL_X = 18, REL_Y = 136;    // ball in the shooter's hands (relative to feet)

// points
static const int PTS_SWISH = 3, PTS_BANK = 2, PTS_RIMIN = 1;
static const int BONUS_FAR = 1, BONUS_NOPREVIEW = 1;

// ------------------------------------------------------------------- levels
struct Level {
    double hoopX, rimY, time;   // backboard x, rim height, time limit
    int    target;              // points needed to clear the level
    double amp, freq;           // moving hoop (vertical amplitude / speed)
    double spots[3];            // 3 shooting spots (player x)
    double react, jump;         // defender reaction delay / jump speed
};
static const Level LV[5] = {
    {680, 330, 60,  6,  0, 0.0, {120, 200, 280}, 0.60, 300},
    {700, 340, 55,  8,  0, 0.0, {110, 200, 300}, 0.50, 330},
    {710, 330, 50,  8, 25, 1.2, {100, 210, 320}, 0.42, 360},
    {720, 350, 45, 10, 40, 1.5, { 90, 220, 340}, 0.35, 390},
    {730, 340, 40, 10, 55, 1.9, { 80, 230, 360}, 0.28, 420}};
// preview inaccuracy per shooting spot (degrees / power %) - bigger when far
static const double PREV_ERR_ANG[3] = {0.3, 2.0, 5.0};
static const double PREV_ERR_PWR[3] = {0.4, 3.0, 7.0};

// -------------------------------------------------------------------- types
struct Ball { double x = 0, y = 0, vx = 0, vy = 0, w = 0, ang = 0; };
struct Shot {
    bool board = false, rim = false, scored = false, justScored = false;
    bool blocked = false;
    int floorBounces = 0;
};
struct Hoop { double bx, rimY, rx, lx; };   // board face x, rim y, right/left rim circle x
struct Frame { double x, y, ang, dy; };
struct Particle { double x, y, vx, vy, rot, vr, life; float c[3]; };
enum State { ST_MENU, ST_PLAY, ST_PAUSE, ST_CLEAR, ST_OVER, ST_WIN };
enum Kind { K_SWISH, K_BANK, K_RIMIN };

// ------------------------------------------------------------- game globals
static State  state = ST_MENU;
static int    level = 0, spot = 0;
static double angleDeg = 52, power = 50;
static bool   previewOn = true;
static double timeLeft = 60, hoopT = 0, hoopDy = 0;
static int    score = 0, levelScore = 0, streak = 0, bestStreak = 0, best = 0;
static int    shots = 0, made = 0, nSwish = 0, nBank = 0, nRim = 0, nBlock = 0;
static bool   keyUp = false, keyDown = false, keyLeft = false, keyRight = false;

static Ball   ball;
static Shot   shot;
static bool   inFlight = false;
static double shotTime = 0, shootAnim = 9;
static int    stepCount = 0;
static std::vector<Frame> rec, lastShot;
static bool   replaying = false;
static double replayT = 0;
static std::vector<Particle> confetti;

static std::string msg;
static double msgTimer = 0;
static float  msgCol[3] = {1, 1, 1};
static double accum = 0, clockT = 0;
static int    lastMs = 0;
static int    winW = 1000, winH = 750;
static GLuint bgList = 0, floorList = 0;
static bool   demo = false; static double demoT = 0; static int demoPhase = 0;
static double gAlpha = 1.0;                      // global alpha (reflections)
// shot cinematics: zoom/pan camera, slow motion, shake, motion blur (M toggles)
static bool   cineOn = true;
static double timeScale = 1, slowHold = 0, shakeAmp = 0, shakeT = 0, flashA = 0, barsA = 0, blurAmt = 0;
static double camX = 400, camY = 300, camZ = 1, camRot = 0;   // look-at point, zoom, tilt (degrees)
static int    vpX = 0, vpY = 0, vpW = 1000, vpH = 750;        // letterboxed viewport in window pixels
static GLuint blurTex = 0; static int blurTW = 0, blurTH = 0; static bool blurValid = false;

// net (Verlet spring-mass chain)
static const int NX = 7, NY = 6;
static const double NET_SEG = 9.0;
struct NetPt { double x, y, px, py; };
static NetPt net[NY][NX];

// defender
struct Defender { double x = 400, jy = 0, vy = 0, timer = 0; bool air = false, armed = false; };
static Defender def;

// ------------------------------------------------------------------ helpers
static double playerX() { return LV[level].spots[spot]; }
static double frand() { return rand() / (double)RAND_MAX; }

static Hoop getHoop(double dy) {
    Hoop h;
    h.bx = LV[level].hoopX;
    h.rimY = LV[level].rimY + dy;
    h.rx = h.bx - RIM_R - 1.0;
    h.lx = h.rx - RIM_W;
    return h;
}

static void setMsg(const std::string& s, float r, float g, float b, double t = 1.8) {
    msg = s; msgCol[0] = r; msgCol[1] = g; msgCol[2] = b; msgTimer = t;
}

static void loadBest() {
    FILE* f = fopen("best.txt", "r");
    if (f) { if (fscanf(f, "%d", &best) != 1) best = 0; fclose(f); }
}
static void saveBest() {
    if (score > best) best = score;
    FILE* f = fopen("best.txt", "w");
    if (f) { fprintf(f, "%d\n", best); fclose(f); }
}

// ======================================================================
//  PHYSICS
// ======================================================================
struct Hit { bool hit = false; double t = 2, nx = 0, ny = 0, hx = 0, hy = 0; int kind = 0; };

// swept moving point (ball centre) vs circle of radius R
static void testCircle(double x0, double y0, double dx, double dy,
                       double cx, double cy, double R, Hit& h, int kind) {
    double fx = x0 - cx, fy = y0 - cy;
    double c = fx * fx + fy * fy - R * R;
    if (c < 0) {                                   // already overlapping: push out
        double d = sqrt(fx * fx + fy * fy);
        if (d < 1e-9) { fx = 0; fy = 1; d = 1; }
        if (h.t > 0) {
            h.hit = true; h.t = 0; h.nx = fx / d; h.ny = fy / d; h.kind = kind;
            h.hx = cx + h.nx * (R + 0.02); h.hy = cy + h.ny * (R + 0.02);
        }
        return;
    }
    double a = dx * dx + dy * dy;
    if (a < 1e-12) return;
    double b = 2 * (fx * dx + fy * dy);
    double disc = b * b - 4 * a * c;
    if (disc < 0) return;
    double t = (-b - sqrt(disc)) / (2 * a);
    if (t < 0 || t > 1 || t >= h.t) return;
    double px = x0 + dx * t - cx, py = y0 + dy * t - cy;
    double d = sqrt(px * px + py * py);
    h.hit = true; h.t = t; h.nx = px / d; h.ny = py / d; h.kind = kind;
    h.hx = x0 + dx * t + h.nx * 0.02; h.hy = y0 + dy * t + h.ny * 0.02;
}

// swept point vs axis aligned box (already expanded by the ball radius)
static void testBox(double x0, double y0, double dx, double dy,
                    double xmin, double ymin, double xmax, double ymax, Hit& h, int kind) {
    if (x0 > xmin && x0 < xmax && y0 > ymin && y0 < ymax) {   // inside: push out
        double l = x0 - xmin, r = xmax - x0, b = y0 - ymin, t = ymax - y0;
        double m = std::min(std::min(l, r), std::min(b, t));
        if (h.t > 0) {
            h.hit = true; h.t = 0; h.kind = kind; h.hx = x0; h.hy = y0; h.nx = h.ny = 0;
            if (m == l) { h.nx = -1; h.hx = xmin - 0.02; }
            else if (m == r) { h.nx = 1; h.hx = xmax + 0.02; }
            else if (m == b) { h.ny = -1; h.hy = ymin - 0.02; }
            else { h.ny = 1; h.hy = ymax + 0.02; }
        }
        return;
    }
    double tmin = 0, tmax = 1; int axis = -1; double sgn = 0;
    for (int a = 0; a < 2; a++) {
        double p0 = a ? y0 : x0, d = a ? dy : dx;
        double lo = a ? ymin : xmin, hi = a ? ymax : xmax;
        if (fabs(d) < 1e-12) { if (p0 < lo || p0 > hi) return; }
        else {
            double t1 = (lo - p0) / d, t2 = (hi - p0) / d, s = -1;
            if (t1 > t2) { std::swap(t1, t2); s = 1; }
            if (t1 > tmin) { tmin = t1; axis = a; sgn = s; }
            tmax = std::min(tmax, t2);
            if (tmin > tmax) return;
        }
    }
    if (axis < 0 || tmin >= h.t) return;
    h.hit = true; h.t = tmin; h.kind = kind;
    h.nx = axis == 0 ? sgn : 0; h.ny = axis == 1 ? sgn : 0;
    h.hx = x0 + dx * tmin + h.nx * 0.02; h.hy = y0 + dy * tmin + h.ny * 0.02;
}

// One fixed step of ball physics. Used by the real shot AND by the preview.
static void stepBall(Ball& b, Shot& f, double dt, const Hoop& h) {
    // forces: gravity, air drag, Magnus (backspin => lift)
    double sp = sqrt(b.vx * b.vx + b.vy * b.vy);
    double ax = -DRAG * sp * b.vx - MAGNUS * b.w * b.vy;
    double ay = -G - DRAG * sp * b.vy + MAGNUS * b.w * b.vx;
    b.vx += ax * dt; b.vy += ay * dt;
    b.w *= exp(-0.35 * dt);
    b.ang += b.w * dt;

    double prevY = b.y;
    double x0 = b.x, y0 = b.y;
    double dx = b.vx * dt, dy = b.vy * dt;
    for (int it = 0; it < 4; it++) {                 // swept collision, a few bounces/step
        Hit ht;
        testCircle(x0, y0, dx, dy, h.rx, h.rimY, BALL_R + RIM_R, ht, 1);
        testCircle(x0, y0, dx, dy, h.lx, h.rimY, BALL_R + RIM_R, ht, 1);
        testBox(x0, y0, dx, dy, h.bx - BALL_R, h.rimY - 18 - BALL_R,
                h.bx + 8 + BALL_R, h.rimY + 72 + BALL_R, ht, 2);
        if (!ht.hit) { x0 += dx; y0 += dy; break; }
        x0 = ht.hx; y0 = ht.hy;
        double vn = b.vx * ht.nx + b.vy * ht.ny;
        if (vn < 0) {
            double e = ht.kind == 2 ? 0.72 : 0.58;      // energy loss on impact
            if (-vn > 25) { if (ht.kind == 2) f.board = true; else f.rim = true; }
            b.vx -= (1 + e) * vn * ht.nx;
            b.vy -= (1 + e) * vn * ht.ny;
            b.w *= 0.6;
        }
        double left = 1.0 - ht.t;
        dx = b.vx * dt * left; dy = b.vy * dt * left;
    }
    b.x = x0; b.y = y0;

    // floor bounce with energy loss
    if (b.y < FLOOR_Y + BALL_R) {
        b.y = FLOOR_Y + BALL_R;
        if (b.vy < 0) {
            if (-b.vy > 70) f.floorBounces++;
            b.vy = -b.vy * 0.66;
            if (fabs(b.vy) < 45) b.vy = 0;
            b.vx *= 0.92; b.w *= 0.8;
        }
        b.vx *= exp(-1.2 * dt);                       // rolling friction
    }
    // side walls
    if (b.x < BALL_R && b.vx < 0) { b.x = BALL_R; b.vx = -b.vx * 0.6; }
    if (b.x > W - BALL_R && b.vx > 0) { b.x = W - BALL_R; b.vx = -b.vx * 0.6; }

    // basket: ball centre crosses the rim line downward, between the rim circles
    if (!f.scored && prevY > h.rimY && b.y <= h.rimY && b.vy < 0 && b.x > h.lx && b.x < h.rx) {
        f.scored = true; f.justScored = true;
    }
}

// ---- net -------------------------------------------------------------
static double netRowW(int j) { return RIM_W * (1.0 - 0.38 * j / (NY - 1)); }

static void netInit(const Hoop& h) {
    double cx = (h.lx + h.rx) * 0.5;
    for (int j = 0; j < NY; j++)
        for (int i = 0; i < NX; i++) {
            NetPt& p = net[j][i];
            p.x = cx - netRowW(j) / 2 + netRowW(j) * i / (NX - 1);
            p.y = h.rimY - j * NET_SEG;
            p.px = p.x; p.py = p.y;
        }
}

static void netSolve(NetPt& a, NetPt& b, double rest, bool pa, bool pb) {
    double dx = b.x - a.x, dy = b.y - a.y, d = sqrt(dx * dx + dy * dy);
    if (d < 1e-9) return;
    double diff = (d - rest) / d;
    double wa = pa ? 0 : (pb ? 1 : 0.5), wb = pb ? 0 : (pa ? 1 : 0.5);
    a.x += dx * diff * wa; a.y += dy * diff * wa;
    b.x -= dx * diff * wb; b.y -= dy * diff * wb;
}

// returns number of contacts with the ball (used to slow the ball)
static int netStep(const Hoop& h, const Ball* b) {
    for (int j = 1; j < NY; j++)
        for (int i = 0; i < NX; i++) {
            NetPt& p = net[j][i];
            double vx = (p.x - p.px) * 0.985, vy = (p.y - p.py) * 0.985;
            p.px = p.x; p.py = p.y;
            p.x += vx; p.y += vy - 700.0 * DT * DT;
        }
    int contacts = 0;
    for (int iter = 0; iter < 4; iter++) {
        for (int i = 0; i < NX; i++) {                      // pin top row to the rim
            net[0][i].x = h.lx + (h.rx - h.lx) * i / (NX - 1);
            net[0][i].y = h.rimY;
        }
        for (int j = 0; j < NY; j++)
            for (int i = 0; i < NX; i++) {
                if (i + 1 < NX) netSolve(net[j][i], net[j][i + 1], netRowW(j) / (NX - 1), j == 0, j == 0);
                if (j + 1 < NY) netSolve(net[j][i], net[j + 1][i], NET_SEG, j == 0, false);
            }
        if (b && iter == 3) {                                // ball pushes the net out of the way
            for (int j = 1; j < NY; j++)
                for (int i = 0; i < NX; i++) {
                    NetPt& p = net[j][i];
                    double dx = p.x - b->x, dy = p.y - b->y, d = sqrt(dx * dx + dy * dy);
                    double minD = BALL_R + 1.5;
                    if (d < minD && d > 1e-9) {
                        p.x = b->x + dx / d * minD; p.y = b->y + dy / d * minD; contacts++;
                    }
                }
        }
    }
    return contacts;
}

// ---- defender --------------------------------------------------------
static void defenderStep(const Hoop& h) {
    const Level& L = LV[level];
    if (!def.air) {                                    // track the shooter
        double tx = playerX() + 0.30 * (h.bx - playerX());
        double sp = 80 + 20 * level;
        double d = tx - def.x;
        double mv = std::max(-sp * DT, std::min(sp * DT, d));
        def.x += mv;
    }
    if (def.armed) {                                   // reaction delay, then jump
        def.timer -= DT;
        if (def.timer <= 0 && !def.air) { def.air = true; def.vy = L.jump; }
    }
    if (def.air) {
        def.jy += def.vy * DT; def.vy -= G * DT;
        if (def.jy <= 0) { def.jy = 0; def.air = false; def.armed = false; }
    }
}

static bool defenderBlock(Ball& b, Shot& f) {
    if (f.blocked) return false;
    double top = FLOOR_Y + def.jy + ((def.armed || def.air) ? 152 : 128);   // raised hands / head
    if (fabs(b.x - def.x) < 24 + BALL_R && b.y > FLOOR_Y + def.jy && b.y < top + BALL_R) {
        b.vx = -fabs(b.vx) * 0.35 - 40;
        b.vy = -fabs(b.vy) * 0.2 - 120;
        f.blocked = true;
        return true;
    }
    return false;
}

// ======================================================================
//  GAME FLOW
// ======================================================================
static Ball launchBall(double angD, double pw) {
    Ball b;
    double a = angD * PI / 180.0, v = 300.0 + 9.5 * pw;
    b.x = playerX() + REL_X; b.y = FLOOR_Y + REL_Y;
    b.vx = v * cos(a); b.vy = v * sin(a);
    b.w = BACKSPIN; b.ang = 0;
    return b;
}

static void startLevel(int n) {
    level = n;
    const Level& L = LV[n];
    timeLeft = L.time; levelScore = 0; hoopT = 0; hoopDy = 0;
    streak = 0; inFlight = false; replaying = false;
    lastShot.clear(); rec.clear(); confetti.clear();
    netInit(getHoop(0));
    def = Defender(); def.x = playerX() + 150;
    msgTimer = 0; accum = 0; shootAnim = 9;
}

static void startGame() {
    score = 0; shots = made = nSwish = nBank = nRim = nBlock = 0; bestStreak = 0;
    spot = 0;
    startLevel(0);
    state = ST_PLAY;
}

static void startReplay() {
    if (lastShot.size() < 3) return;
    replaying = true; replayT = 0;
}

static void endLevel(bool cleared) {
    inFlight = false;
    if (cleared) {
        int bonus = (int)(timeLeft / 5.0);
        score += bonus;
        state = (level == 4) ? ST_WIN : ST_CLEAR;
    } else state = ST_OVER;
    if (state != ST_CLEAR) saveBest();
    startReplay();
}

static void shoot() {
    if (inFlight || state != ST_PLAY || replaying) return;
    ball = launchBall(angleDeg, power);
    shot = Shot();
    inFlight = true; shotTime = 0; stepCount = 0;
    rec.clear();
    shots++;
    def.armed = true; def.timer = LV[level].react;
    shootAnim = 0;
}

static void spawnConfetti(double x, double y, int n) {
    static const float pal[6][3] = {{1, 0.55f, 0.1f}, {1, 0.85f, 0.2f}, {0.2f, 0.45f, 1}, {1, 1, 1}, {0.9f, 0.2f, 0.3f}, {0.3f, 0.85f, 0.5f}};
    for (int i = 0; i < n; i++) {
        Particle p; double a = PI * (0.15 + 0.7 * frand()), s = 120 + frand() * 260;
        p.x = x; p.y = y; p.vx = cos(a) * s; p.vy = sin(a) * s;
        p.rot = frand() * 360; p.vr = (frand() - 0.5) * 900; p.life = 1.6 + frand() * 1.0;
        int k = rand() % 6; p.c[0] = pal[k][0]; p.c[1] = pal[k][1]; p.c[2] = pal[k][2];
        confetti.push_back(p);
    }
}

static void onScore() {
    Kind k;
    if (shot.rim) k = K_RIMIN;
    else if (shot.board) k = K_BANK;
    else k = K_SWISH;
    int pts = 0; std::string name;
    if (k == K_SWISH) { pts = PTS_SWISH; name = "SWISH!"; nSwish++; }
    else if (k == K_BANK) { pts = PTS_BANK; name = "BANK SHOT"; nBank++; }
    else { pts = PTS_RIMIN; name = "RIM-IN"; nRim++; }
    if (spot == 2) pts += BONUS_FAR;
    if (!previewOn) pts += BONUS_NOPREVIEW;
    streak++; if (streak > bestStreak) bestStreak = streak;
    if (streak >= 3) pts += 1;                            // hot-streak bonus
    made++; levelScore += pts; score += pts;
    if (score > best) best = score;
    char buf[64]; snprintf(buf, sizeof buf, "%s  +%d", name.c_str(), pts);
    setMsg(buf, 1.0f, 0.75f, 0.15f);
    Hoop h = getHoop(hoopDy);
    spawnConfetti((h.lx + h.rx) / 2, h.rimY + 6, k == K_RIMIN ? 50 : 110);
    slowHold = 0.6; flashA = 0.35; shakeAmp = std::max(shakeAmp, 5.0);
}

static void endShot() {
    inFlight = false;
    if (rec.size() > 2) lastShot = rec;
    if (!shot.scored) {
        streak = 0;
        if (shot.blocked) { nBlock++; setMsg("BLOCKED!", 0.95f, 0.25f, 0.2f); }
        else setMsg("MISS", 0.35f, 0.4f, 0.6f);
    }
    if (levelScore >= LV[level].target) endLevel(true);
}

static void flightStep(const Hoop& h) {
    double v0x = ball.vx, v0y = ball.vy;
    stepBall(ball, shot, DT, h);
    int c = netStep(h, &ball);
    if (c > 0) { ball.vx *= exp(-5.0 * DT); ball.vy *= exp(-2.2 * DT); }
    double dvx = ball.vx - v0x, dvy = ball.vy - v0y + G * DT, dv = sqrt(dvx * dvx + dvy * dvy);
    if (dv > 120) shakeAmp = std::max(shakeAmp, std::min(9.0, dv * 0.018));   // impact -> camera shake
    defenderBlock(ball, shot);
    shotTime += DT;
    if ((stepCount++ & 3) == 0) { Frame fr = {ball.x, ball.y, ball.ang, hoopDy}; rec.push_back(fr); }
    if (shot.justScored) { shot.justScored = false; onScore(); }

    double sp = sqrt(ball.vx * ball.vx + ball.vy * ball.vy);
    bool resting = ball.y <= FLOOR_Y + BALL_R + 0.5 && sp < 20;
    bool scoredLanded = shot.scored && ball.y <= FLOOR_Y + BALL_R + 0.5;
    if (shot.floorBounces >= 3 || resting || scoredLanded || ball.x > W + 40 || ball.x < -40 || shotTime > 7.0)
        endShot();
}

static void updateConfetti(double dt) {
    for (auto& p : confetti) {
        p.vy -= 520 * dt; double k = exp(-2.0 * dt); p.vx *= k; p.vy *= exp(-0.8 * dt);
        p.x += p.vx * dt; p.y += p.vy * dt; p.rot += p.vr * dt; p.life -= dt;
        if (p.y < FLOOR_Y + 1) { p.y = FLOOR_Y + 1; p.vx = p.vy = 0; p.vr = 0; }
    }
    confetti.erase(std::remove_if(confetti.begin(), confetti.end(), [](const Particle& p) { return p.life <= 0; }), confetti.end());
}

// cinematic camera target: chase the ball, then zoom in on the rim as it arrives
static void updateCamera(double dt) {
    double tx = 400, ty = 300, tz = 1, tr = 0;
    if (cineOn && inFlight && state == ST_PLAY && !replaying) {
        Hoop h = getHoop(hoopDy);
        double rx = (h.lx + h.rx) / 2, ry = h.rimY;
        double dx = ball.x - rx, dy = ball.y - ry, d = sqrt(dx * dx + dy * dy);
        double w = std::max(0.0, std::min(1.0, (300 - d) / 200)); w = w * w * (3 - 2 * w);
        double chx = ball.x + (rx - ball.x) * 0.3 + ball.vx * 0.12, chy = ball.y + (ry - ball.y) * 0.2;
        tx = chx + (rx - 20 - chx) * w; ty = chy + (ry - 10 - chy) * w;
        tz = 1.55 + 0.75 * w;
        tr = -2.5 * (1 - w) + 1.5 * w;                           // slight dutch tilt
    }
    double k = 1.0 - exp(-(inFlight ? 6.0 : 4.0) * dt);
    camX += (tx - camX) * k; camY += (ty - camY) * k; camZ += (tz - camZ) * k; camRot += (tr - camRot) * k;
    double hw = 400 / camZ + 12, hh = 300 / camZ + 12;          // keep the view inside the gym
    camX = std::max(hw, std::min(W - hw, camX)); camY = std::max(hh, std::min(H - hh, camY));
}

static void update(double dt) {
    if (msgTimer > 0) msgTimer -= dt;
    // ---- shot cinematics (real time) ----
    {
        bool cine = cineOn && inFlight && state == ST_PLAY && !replaying;
        double ts = 1.0;
        if (cine) {
            Hoop h = getHoop(hoopDy);
            double dx = ball.x - (h.lx + h.rx) / 2, dy = ball.y - h.rimY;
            if ((sqrt(dx * dx + dy * dy) < 75 && ball.vy < 60) || slowHold > 0) ts = 0.3;   // bullet time at the rim
        }
        if (slowHold > 0) slowHold -= dt;
        timeScale += (ts - timeScale) * (1.0 - exp(-10.0 * dt));
        if (!inFlight) timeScale = 1.0;
        shakeAmp *= exp(-7.0 * dt); flashA *= exp(-5.0 * dt); shakeT += dt;
        barsA += ((cine ? 1.0 : 0.0) - barsA) * (1.0 - exp(-5.0 * dt));
        blurAmt += ((cine ? 0.5 : 0.0) - blurAmt) * (1.0 - exp(-(cine ? 5.0 : 14.0) * dt));
        if (state != ST_PAUSE) updateCamera(dt);
        dt *= timeScale;                                          // the game runs slower in bullet time
    }

    if (state == ST_PLAY && !inFlight && !replaying) {
        if (keyUp) angleDeg += 40 * dt;
        if (keyDown) angleDeg -= 40 * dt;
        if (keyRight) power += 45 * dt;
        if (keyLeft) power -= 45 * dt;
        angleDeg = std::max(10.0, std::min(85.0, angleDeg));
        power = std::max(0.0, std::min(100.0, power));
    }
    if (state != ST_PAUSE) updateConfetti(dt);

    if (replaying) {
        replayT += dt * REPLAY_SPEED * 60.0;
        if (replayT >= (double)lastShot.size() + 20) {
            if (state == ST_PLAY) replaying = false; else replayT = 0;
        }
        return;
    }
    if (state != ST_PLAY) return;

    shootAnim += dt;
    timeLeft -= dt;
    accum += dt;
    while (accum >= DT && state == ST_PLAY) {
        accum -= DT;
        hoopT += DT;
        hoopDy = LV[level].amp * sin(LV[level].freq * hoopT);
        Hoop h = getHoop(hoopDy);
        defenderStep(h);
        if (inFlight) flightStep(h); else netStep(h, nullptr);
    }
    if (state == ST_PLAY && timeLeft <= 0) {
        timeLeft = 0;
        endLevel(levelScore >= LV[level].target);
    }
}

// ======================================================================
//  DRAWING PRIMITIVES
// ======================================================================
static void col(double r, double g, double b, double a = 1.0) { glColor4d(r, g, b, a * gAlpha); }
static void colv(const float c[3], double k = 1.0, double a = 1.0) { col(c[0] * k, c[1] * k, c[2] * k, a); }
static void fillRect(double x, double y, double w, double h) {
    glBegin(GL_QUADS); glVertex2d(x, y); glVertex2d(x + w, y); glVertex2d(x + w, y + h); glVertex2d(x, y + h); glEnd();
}
static void gradRect(double x, double y, double w, double h, const float b[4], const float t[4]) {
    glBegin(GL_QUADS);
    glColor4f(b[0], b[1], b[2], b[3] * (float)gAlpha); glVertex2d(x, y); glVertex2d(x + w, y);
    glColor4f(t[0], t[1], t[2], t[3] * (float)gAlpha); glVertex2d(x + w, y + h); glVertex2d(x, y + h);
    glEnd();
}
static void fillEllipse(double cx, double cy, double rx, double ry, int n = 28) {
    glBegin(GL_TRIANGLE_FAN); glVertex2d(cx, cy);
    for (int i = 0; i <= n; i++) glVertex2d(cx + rx * cos(2 * PI * i / n), cy + ry * sin(2 * PI * i / n));
    glEnd();
}
static void fillCircle(double cx, double cy, double r, int n = 24) { fillEllipse(cx, cy, r, r, n); }
static void softEllipse(double cx, double cy, double rx, double ry, const float c[4]) {   // alpha fades to the edge
    glBegin(GL_TRIANGLE_FAN); glColor4f(c[0], c[1], c[2], c[3] * (float)gAlpha); glVertex2d(cx, cy);
    glColor4f(c[0], c[1], c[2], 0);
    for (int i = 0; i <= 32; i++) glVertex2d(cx + rx * cos(2 * PI * i / 32), cy + ry * sin(2 * PI * i / 32));
    glEnd();
}
static void line(double x1, double y1, double x2, double y2) { glBegin(GL_LINES); glVertex2d(x1, y1); glVertex2d(x2, y2); glEnd(); }
// tapered capsule
static void capsule(double ax, double ay, double bx, double by, double r1, double r2) {
    double dx = bx - ax, dy = by - ay, l = sqrt(dx * dx + dy * dy);
    if (l > 1e-6) {
        double nx = -dy / l, ny = dx / l;
        glBegin(GL_QUADS);
        glVertex2d(ax + nx * r1, ay + ny * r1); glVertex2d(bx + nx * r2, by + ny * r2);
        glVertex2d(bx - nx * r2, by - ny * r2); glVertex2d(ax - nx * r1, ay - ny * r1);
        glEnd();
    }
    fillCircle(ax, ay, r1, 18); fillCircle(bx, by, r2, 18);
}
static const float INK[3] = {0.10f, 0.07f, 0.09f};
static const double OL = 1.8;                       // cartoon outline width
// outlined, shaded body part
static void part(double ax, double ay, double bx, double by, double r1, double r2, const float c[3], double k = 1.0) {
    colv(INK); capsule(ax, ay, bx, by, r1 + OL, r2 + OL);
    colv(c, k); capsule(ax, ay, bx, by, r1, r2);
    col(1, 1, 1, 0.22 * k); capsule(ax - r1 * 0.25, ay + r1 * 0.35, bx - r2 * 0.25, by + r2 * 0.35, r1 * 0.35, r2 * 0.35);
}
static void blob(double cx, double cy, double rx, double ry, const float c[3], double k = 1.0) {
    colv(INK); fillEllipse(cx, cy, rx + OL, ry + OL);
    colv(c, k); fillEllipse(cx, cy, rx, ry);
}
static double strokeLen(const std::string& s, void* font) { double w = 0; for (char c : s) w += glutStrokeWidth(font, c); return w; }
static void strokeCentered(const std::string& s, double h, void* font = GLUT_STROKE_ROMAN) {
    double sc = h / 119.05, w = strokeLen(s, font);
    glPushMatrix(); glScaled(sc, sc, 1); glTranslated(-w / 2, 0, 0);
    for (char c : s) glutStrokeCharacter(font, c);
    glPopMatrix();
}
static void text(double x, double y, const std::string& s, void* font = GLUT_BITMAP_HELVETICA_12) {
    glRasterPos2d(x, y); for (char c : s) glutBitmapCharacter(font, c);
}
static int textW(const std::string& s, void* font) { int w = 0; for (char c : s) w += glutBitmapWidth(font, c); return w; }
static void textC(double cx, double y, const std::string& s, void* font = GLUT_BITMAP_HELVETICA_18) { text(cx - textW(s, font) / 2.0, y, s, font); }
static void bigText(double cx, double y, double h, const std::string& s, const float c[3], float lw = 3.0f, void* font = GLUT_STROKE_ROMAN, double alpha = 1.0) {
    glPushMatrix(); glTranslated(cx, y, 0);
    glColor4d(0.05, 0.04, 0.08, 0.85 * alpha); glLineWidth(lw + 4); strokeCentered(s, h, font);
    glColor4d(c[0], c[1], c[2], alpha); glLineWidth(lw); strokeCentered(s, h, font);
    glPopMatrix(); glLineWidth(1.0f);
}
static void roundRect(double x, double y, double w, double h, double r, const float top[4], const float bot[4], bool outline = false) {
    glBegin(outline ? GL_LINE_LOOP : GL_POLYGON);
    const double cx[4] = {x + w - r, x + r, x + r, x + w - r}, cy[4] = {y + h - r, y + h - r, y + r, y + r};
    for (int c = 0; c < 4; c++)
        for (int i = 0; i <= 6; i++) {
            double a = (c * 90 + i * 15) * PI / 180, px = cx[c] + r * cos(a), py = cy[c] + r * sin(a), k = (py - y) / h;
            glColor4f(bot[0] + (top[0] - bot[0]) * (float)k, bot[1] + (top[1] - bot[1]) * (float)k, bot[2] + (top[2] - bot[2]) * (float)k, (bot[3] + (top[3] - bot[3]) * (float)k) * (float)gAlpha);
            glVertex2d(px, py);
        }
    glEnd();
}
static void panel(double x, double y, double w, double h, double r = 10) {
    const float t[4] = {0.12f, 0.15f, 0.30f, 0.92f}, b[4] = {0.04f, 0.05f, 0.12f, 0.94f}, o[4] = {1.0f, 0.55f, 0.15f, 0.95f};
    roundRect(x, y, w, h, r, t, b); glLineWidth(2.0f); roundRect(x, y, w, h, r, o, o, true); glLineWidth(1.0f);
}

// 2-bone IK in 2D, side = +1/-1 picks which way the joint bends
static void ik2(double sx, double sy, double tx, double ty, double L1, double L2, double side, double& ex, double& ey) {
    double dx = tx - sx, dy = ty - sy, d = sqrt(dx * dx + dy * dy);
    if (d < 1e-6) { ex = sx; ey = sy - L1; return; }
    double dd = std::max(fabs(L1 - L2) + 1e-3, std::min(d, L1 + L2 - 1e-3));
    double a = (L1 * L1 - L2 * L2 + dd * dd) / (2 * dd), h = sqrt(std::max(0.0, L1 * L1 - a * a));
    double ux = dx / d, uy = dy / d;
    ex = sx + ux * a - uy * h * side; ey = sy + uy * a + ux * h * side;
}

// ======================================================================
//  ATHLETES (side view, body space faces +X, feet at y = 0)
// ======================================================================
struct Look { float jersey[3], trim[3], shorts[3], skin[3], hair[3], shoe[3]; const char* num; bool band; };
static const Look SHOOTER = {{0.13f, 0.38f, 0.88f}, {1.0f, 0.62f, 0.12f}, {0.10f, 0.28f, 0.72f}, {0.84f, 0.62f, 0.45f}, {0.12f, 0.08f, 0.06f}, {0.98f, 0.98f, 0.98f}, "7", true};
static const Look DEFENDER = {{0.85f, 0.14f, 0.16f}, {0.98f, 0.98f, 0.98f}, {0.72f, 0.10f, 0.12f}, {0.55f, 0.36f, 0.24f}, {0.07f, 0.05f, 0.04f}, {0.15f, 0.15f, 0.18f}, "23", false};
struct Pose { double hipY, nf[2], ff[2], nh[2], fh[2], lean; };
enum PoseMode { P_IDLE, P_HOLD, P_SHOOT, P_GUARD, P_BLOCK };

static Pose makePose(PoseMode m, double t, double ang) {
    Pose p; p.lean = 0;
    p.nf[0] = 7; p.nf[1] = 8; p.ff[0] = -7; p.ff[1] = 8; p.hipY = 63;
    switch (m) {
    case P_IDLE: p.nh[0] = 10; p.nh[1] = 58; p.fh[0] = -6; p.fh[1] = 60; break;
    case P_HOLD: p.hipY = 60; p.nh[0] = REL_X - 8; p.nh[1] = REL_Y - 10; p.fh[0] = REL_X + 9; p.fh[1] = REL_Y - 1; p.lean = 2; break;
    case P_SHOOT: {
        double k = std::min(1.0, t / 0.15), a = std::min(82.0, ang + 20) * PI / 180, a2 = a - 0.14;
        double sx = 2, sy = p.hipY + 36;
        double nx = sx + cos(a) * 45, ny = sy + sin(a) * 45, fx = sx + cos(a2) * 42, fy = sy + sin(a2) * 42;
        p.nh[0] = (REL_X - 8) + (nx - (REL_X - 8)) * k; p.nh[1] = (REL_Y - 10) + (ny - (REL_Y - 10)) * k;
        p.fh[0] = (REL_X + 9) + (fx - (REL_X + 9)) * k; p.fh[1] = (REL_Y - 1) + (fy - (REL_Y - 1)) * k;
        if (t < 0.6) { p.nf[0] = 4; p.nf[1] = 2; p.ff[0] = -6; p.ff[1] = 4; p.hipY = 64; }   // toes pointed in the air
        if (t > 1.4) {                                                                       // arms come down
            double u = std::min(1.0, (t - 1.4) / 0.5);
            p.nh[0] += (10 - p.nh[0]) * u; p.nh[1] += (58 - p.nh[1]) * u; p.fh[0] += (-6 - p.fh[0]) * u; p.fh[1] += (60 - p.fh[1]) * u;
        }
        break; }
    case P_GUARD: p.hipY = 54; p.nf[0] = 13; p.ff[0] = -13; p.nh[0] = 27; p.nh[1] = 96; p.fh[0] = 19; p.fh[1] = 100; p.lean = 4; break;
    case P_BLOCK: p.hipY = 63; p.nh[0] = 8; p.nh[1] = 150; p.fh[0] = 0; p.fh[1] = 148; p.nf[1] = 3; p.ff[1] = 5; break;
    }
    return p;
}

static void drawLeg(const Look& L, double hx, double hy, const double f[2], double k) {
    double kx, ky; ik2(hx, hy, f[0], f[1], 30, 30, 1, kx, ky);
    part(hx, hy, kx, ky, 7.5, 6.0, L.skin, k);
    part(kx, ky, f[0], f[1], 6.0, 4.6, L.skin, k);
    double sx = f[0] + (kx - f[0]) * 0.35, sy = f[1] + (ky - f[1]) * 0.35;
    static const float SOCK[3] = {0.97f, 0.97f, 0.97f};
    part(f[0], f[1], sx, sy, 5.0, 5.4, SOCK, k);              // sock
    double tx = hx + (kx - hx) * 0.55, ty = hy + (ky - hy) * 0.55;
    part(hx, hy, tx, ty, 10.0, 9.4, L.shorts, k);                                               // shorts leg
    { double lx = kx - hx, ly = ky - hy, ll = sqrt(lx * lx + ly * ly); double nx = -ly / ll * 8.6, ny = lx / ll * 8.6;
      colv(L.trim, k); capsule(tx - nx, ty - ny, tx + nx, ty + ny, 1.7, 1.7); }
    // shoe
    blob(f[0] + 5, f[1] - 2.5, 11.5, 5.8, L.shoe, k);
    colv(INK); fillRect(f[0] - 6.5, f[1] - 8.6, 23, 2.6);
    colv(L.trim, k); fillEllipse(f[0] + 4, f[1] - 2, 5, 2.2);
}
static void drawArm(const Look& L, double sx, double sy, const double h[2], double k) {
    double ex, ey; ik2(sx, sy, h[0], h[1], 24, 22, -1, ex, ey);
    part(sx, sy, ex, ey, 6.0, 5.0, L.skin, k);
    part(ex, ey, h[0], h[1], 5.0, 4.2, L.skin, k);
    double wx = h[0] + (ex - h[0]) * 0.2, wy = h[1] + (ey - h[1]) * 0.2;
    colv(L.trim, k); capsule(h[0], h[1], wx, wy, 4.6, 4.8);
    blob(h[0], h[1], 5.2, 5.2, L.skin, k);
}

static void drawAthlete(double x, double jy, bool faceLeft, const Look& L, const Pose& P) {
    glPushMatrix(); glTranslated(x, FLOOR_Y + jy, 0);
    if (faceLeft) glScaled(-1, 1, 1);
    const double BACK_SHADE = 0.72;
    double hy = P.hipY, shx = 2 + P.lean, shy = hy + 36;
    // far side (darker)
    drawArm(L, shx - 3, shy, P.fh, BACK_SHADE);
    drawLeg(L, -3, hy, P.ff, BACK_SHADE);
    // torso + shorts
    blob(0, hy + 2, 13, 10, L.shorts);
    part(0, hy + 4, shx, shy - 2, 12.5, 14.5, L.jersey);
    colv(L.trim); capsule(-1, hy + 9, shx - 1, shy - 4, 1.6, 1.6);                       // side seam
    col(1, 1, 1);                                                                          // number
    glPushMatrix(); glTranslated(shx * 0.5 + 1, hy + 14, 0); if (faceLeft) glScaled(-1, 1, 1);
    glColor4d(L.trim[0], L.trim[1], L.trim[2], gAlpha); glLineWidth(2.4f); strokeCentered(L.num, 13); glLineWidth(1.0f);
    glPopMatrix();
    drawLeg(L, 3, hy, P.nf, 1.0);
    // neck + head
    part(shx + 1, shy, shx + 2, shy + 8, 5.0, 5.0, L.skin);
    double hx = shx + 3, hcy = shy + 17;
    blob(hx, hcy, 12, 12.5, L.skin);
    colv(L.skin); fillEllipse(hx + 11.5, hcy - 1, 3.0, 2.6);                              // nose
    // hair (top/back cap)
    colv(INK); glBegin(GL_TRIANGLE_FAN); glVertex2d(hx, hcy);
    for (int i = 0; i <= 20; i++) { double a = (55 + 165 * i / 20.0) * PI / 180; glVertex2d(hx + 13.8 * cos(a), hcy + 14.3 * sin(a)); } glEnd();
    colv(L.hair); glBegin(GL_TRIANGLE_FAN); glVertex2d(hx, hcy + 1);
    for (int i = 0; i <= 20; i++) { double a = (58 + 160 * i / 20.0) * PI / 180; glVertex2d(hx + 12.2 * cos(a), hcy + 12.8 * sin(a)); } glEnd();
    blob(hx - 2.5, hcy - 1, 2.8, 3.8, L.skin, 0.92);                                     // ear
    colv(INK); fillEllipse(hx + 6.5, hcy + 2, 1.7, 2.2);                                 // eye
    line(hx + 4.5, hcy + 6, hx + 9, hcy + 6.6);                                          // brow
    line(hx + 6, hcy - 6, hx + 9, hcy - 5.6);                                            // mouth
    if (L.band) { colv(L.trim); capsule(hx - 11.5, hcy + 7.5, hx + 10.5, hcy + 8.5, 2.4, 2.4); }
    // near arm in front of the body
    drawArm(L, shx + 3, shy, P.nh, 1.0);
    glPopMatrix();
}

// ======================================================================
//  BACKGROUND (static display lists)
// ======================================================================
static void drawPerson(double x, double y, double s, const float shirt[3], const float skin[3], const float hair[3], bool cheer) {
    if (cheer) { colv(skin, 0.9); capsule(x - 6 * s, y + 14 * s, x - 9 * s, y + 27 * s, 1.8 * s, 1.6 * s); capsule(x + 6 * s, y + 14 * s, x + 9 * s, y + 27 * s, 1.8 * s, 1.6 * s); }
    colv(INK, 1, 0.6); fillEllipse(x, y + 7 * s, 8.4 * s, 9.6 * s);
    colv(shirt); fillEllipse(x, y + 7 * s, 7.2 * s, 8.6 * s);
    colv(skin); fillCircle(x, y + 19 * s, 4.9 * s, 14);
    colv(hair); fillEllipse(x, y + 21.5 * s, 5.0 * s, 2.8 * s, 14);
}

static void buildBackground() {
    srand(7);
    bgList = glGenLists(1);
    glNewList(bgList, GL_COMPILE);
    // light block wall
    const float wb[4] = {0.90f, 0.84f, 0.72f, 1}, wt[4] = {0.97f, 0.93f, 0.84f, 1};
    gradRect(0, FLOOR_Y, W, H - FLOOR_Y, wb, wt);
    col(0.55, 0.45, 0.32, 0.10);
    for (double y = FLOOR_Y + 22; y < H; y += 22) line(0, y, W, y);
    for (int r = 0; (FLOOR_Y + r * 22) < H; r++)
        for (double x = (r % 2) * 22; x < W; x += 44) line(x, FLOOR_Y + r * 22, x, FLOOR_Y + (r + 1) * 22);
    // high windows
    for (int i = 0; i < 4; i++) {
        double x = 48 + i * 132, y = 440, w = 98, h = 76;
        const float st[4] = {0.62f, 0.82f, 0.98f, 1}, sb[4] = {0.88f, 0.95f, 1.0f, 1};
        col(0.45, 0.4, 0.35); fillRect(x - 5, y - 5, w + 10, h + 10);
        gradRect(x, y, w, h, sb, st);
        col(1, 1, 1, 0.35); glBegin(GL_TRIANGLES); glVertex2d(x + 8, y + h - 4); glVertex2d(x + 40, y + h - 4); glVertex2d(x + 8, y + 20); glEnd();
        col(0.95, 0.95, 0.95); fillRect(x + w / 2 - 2, y, 4, h); fillRect(x, y + h / 2 - 2, w, 4);
        col(0.75, 0.7, 0.62); fillRect(x - 8, y - 9, w + 16, 5);
    }
    // stripes
    col(0.13, 0.32, 0.72); fillRect(0, 318, W, 14);
    col(1.0, 0.55, 0.12); fillRect(0, 336, W, 6);
    // championship banners
    const char* bt[4] = {"CHAMPS", "2025", "KHALO", "MVP"};
    const float bc[4][3] = {{0.10f, 0.22f, 0.55f}, {0.62f, 0.10f, 0.14f}, {0.10f, 0.22f, 0.55f}, {0.62f, 0.10f, 0.14f}};
    for (int i = 0; i < 4; i++) {
        double x = 70 + i * 132, y0 = 360, y1 = 425, w = 56;
        col(0.3, 0.3, 0.3); line(x + 6, y1, x + 6, y1 + 10); line(x + w - 6, y1, x + w - 6, y1 + 10);
        colv(bc[i]); glBegin(GL_POLYGON); glVertex2d(x, y1); glVertex2d(x, y0 + 12); glVertex2d(x + w / 2, y0); glVertex2d(x + w, y0 + 12); glVertex2d(x + w, y1); glEnd();
        col(1.0, 0.78, 0.2); glLineWidth(2); glBegin(GL_LINE_LOOP); glVertex2d(x + 3, y1 - 3); glVertex2d(x + 3, y0 + 13); glVertex2d(x + w / 2, y0 + 3.5); glVertex2d(x + w - 3, y0 + 13); glVertex2d(x + w - 3, y1 - 3); glEnd();
        glPushMatrix(); glTranslated(x + w / 2, y0 + 30, 0); col(1, 1, 1); glLineWidth(1.6f); strokeCentered(bt[i], 11); glPopMatrix();
        glLineWidth(1.0f);
    }
    // wall pads behind the hoop
    for (int i = 0; i < 5; i++) {
        double x = 565 + i * 47;
        const float pt[4] = {0.16f, 0.36f, 0.78f, 1}, pb[4] = {0.10f, 0.25f, 0.60f, 1};
        roundRect(x, FLOOR_Y + 2, 45, 92, 5, pt, pb);
    }
    glPushMatrix(); glTranslated(682, FLOOR_Y + 40, 0); col(1, 1, 1, 0.9); glLineWidth(3); strokeCentered("KHALO", 22); glPopMatrix(); glLineWidth(1);
    // bleachers with fans
    static const float shirts[8][3] = {{0.95f, 0.5f, 0.1f}, {0.15f, 0.35f, 0.85f}, {0.95f, 0.95f, 0.96f}, {0.85f, 0.15f, 0.15f},
                                       {0.12f, 0.16f, 0.35f}, {0.95f, 0.8f, 0.2f}, {0.2f, 0.65f, 0.35f}, {0.3f, 0.3f, 0.33f}};
    static const float skins[4][3] = {{0.96f, 0.80f, 0.64f}, {0.84f, 0.62f, 0.45f}, {0.62f, 0.42f, 0.28f}, {0.42f, 0.27f, 0.18f}};
    static const float hairs[3][3] = {{0.1f, 0.07f, 0.05f}, {0.38f, 0.24f, 0.11f}, {0.78f, 0.62f, 0.36f}};
    const int ROWS = 6; const double BX1 = 548, RH = 26;
    for (int r = ROWS - 1; r >= 0; r--) {
        double top = FLOOR_Y + (r + 1) * RH, s = 1.0 - 0.05 * r;
        // riser + seat plank
        col(0.30, 0.22, 0.15); fillRect(0, FLOOR_Y + r * RH, BX1, RH);
        const float pt[4] = {0.82f, 0.60f, 0.36f, 1}, pb[4] = {0.62f, 0.42f, 0.24f, 1};
        gradRect(0, top - 7, BX1, 7, pb, pt);
        col(0.2, 0.14, 0.1); line(0, top - 7, BX1, top - 7);
        if (r == 0) continue;                                   // front row stays empty
        for (double x = 14 + frand() * 8; x < BX1 - 10; x += 21 + frand() * 8) {
            if (frand() < 0.12) continue;
            drawPerson(x, top - 6, s, shirts[rand() % 8], skins[rand() % 4], hairs[rand() % 3], frand() < 0.15);
        }
    }
    { const float hb[4] = {0.93f, 0.88f, 0.78f, 0.30f}, ht[4] = {0.95f, 0.91f, 0.82f, 0.45f}; gradRect(0, FLOOR_Y, BX1, ROWS * RH, hb, ht); }   // push the crowd back
    col(0.25, 0.18, 0.12); fillRect(BX1, FLOOR_Y, 6, ROWS * RH + 4);
    col(0.75, 0.75, 0.78); fillRect(0, FLOOR_Y + ROWS * RH, BX1 + 6, 3);
    glEndList();

    // ---- hardwood floor with perspective planks ----
    floorList = glGenLists(1);
    glNewList(floorList, GL_COMPILE);
    const int N = 8; double ys[N + 1];
    for (int k = 0; k <= N; k++) ys[k] = FLOOR_Y * (1.0 - pow(k / (double)N, 1.3));
    for (int k = 0; k < N; k++) {
        double y0 = ys[k + 1], y1 = ys[k];
        for (double x = -frand() * 120; x < W; ) {
            double len = 90 + frand() * 140, tone = 0.88 + 0.16 * frand();
            const float t[4] = {(float)(0.86 * tone), (float)(0.62 * tone), (float)(0.36 * tone), 1};
            const float b[4] = {(float)(0.76 * tone), (float)(0.53 * tone), (float)(0.29 * tone), 1};
            gradRect(x, y0, len, y1 - y0, b, t);
            col(0.45, 0.28, 0.14, 0.5); line(x, y0, x, y1);
            col(0.5, 0.32, 0.16, 0.12);
            for (int g = 0; g < 2; g++) { double gy = y0 + (y1 - y0) * (0.3 + 0.4 * frand()); line(x + 4, gy, x + len - 4, gy + (frand() - 0.5) * 2); }
            x += len;
        }
        col(0.42, 0.26, 0.13, 0.55); line(0, y0, W, y0);
    }
    // gloss: light pool + window light patches
    const float pool[4] = {1.0f, 0.95f, 0.82f, 0.22f}; softEllipse(380, 78, 420, 34, pool);
    col(0.3, 0.18, 0.08, 0.35); line(0, FLOOR_Y, W, FLOOR_Y);
    const float vb[4] = {0.25f, 0.14f, 0.06f, 0.35f}, vt[4] = {0.25f, 0.14f, 0.06f, 0.0f}; gradRect(0, 0, W, 26, vb, vt);
    glEndList();
}

// ======================================================================
//  SCENE DRAWING
// ======================================================================
static void drawBall(double x, double y, double ang) {
    colv(INK); fillCircle(x, y, BALL_R + 1.4, 28);
    glBegin(GL_TRIANGLE_FAN);                                   // radial shading
    glColor4d(1.0, 0.70, 0.38, gAlpha); glVertex2d(x - 3.5, y + 3.5);
    for (int i = 0; i <= 32; i++) {
        double a = 2 * PI * i / 32, k = 0.5 + 0.5 * cos(a - 2.36);
        glColor4d(0.70 + 0.2 * k, 0.30 + 0.12 * k, 0.07 + 0.05 * k, gAlpha);
        glVertex2d(x + BALL_R * cos(a), y + BALL_R * sin(a));
    }
    glEnd();
    glPushMatrix(); glTranslated(x, y, 0); glRotated(ang * 180.0 / PI, 0, 0, 1);
    colv(INK); glLineWidth(1.4f);
    line(-BALL_R, 0, BALL_R, 0); line(0, -BALL_R, 0, BALL_R);
    for (int s = -1; s <= 1; s += 2) {
        glBegin(GL_LINE_STRIP);
        for (double a = -1.25; a <= 1.25; a += 0.08) {
            double px = s * (1.55 * BALL_R) - s * BALL_R * 1.05 * cos(a), py = BALL_R * 1.05 * sin(a);
            if (px * px + py * py <= BALL_R * BALL_R) glVertex2d(px, py);
        }
        glEnd();
    }
    glLineWidth(1.0f); glPopMatrix();
    col(1, 1, 1, 0.45); fillEllipse(x - 4, y + 5, 3.4, 2.2, 12);
}

static void drawHoop(const Hoop& h) {
    double bx = h.bx, rimY = h.rimY, px = bx + 40;
    // stanchion base and pole
    const float bt[4] = {0.16f, 0.2f, 0.36f, 1}, bb[4] = {0.08f, 0.1f, 0.2f, 1};
    roundRect(bx + 16, FLOOR_Y - 8, 74, 58, 6, bt, bb);
    col(1.0, 0.55, 0.12); fillRect(bx + 16, FLOOR_Y + 40, 74, 4);
    const float pl[4] = {0.55f, 0.57f, 0.62f, 1}, pr[4] = {0.30f, 0.32f, 0.36f, 1};
    glBegin(GL_QUADS);
    glColor4d(pr[0], pr[1], pr[2], gAlpha); glVertex2d(px - 6, FLOOR_Y + 48); glColor4d(pl[0], pl[1], pl[2], gAlpha); glVertex2d(px, FLOOR_Y + 48);
    glVertex2d(px, rimY + 66); glColor4d(pr[0], pr[1], pr[2], gAlpha); glVertex2d(px - 6, rimY + 66);
    glColor4d(pl[0], pl[1], pl[2], gAlpha); glVertex2d(px, FLOOR_Y + 48); glColor4d(pr[0], pr[1], pr[2], gAlpha); glVertex2d(px + 6, FLOOR_Y + 48);
    glVertex2d(px + 6, rimY + 66); glColor4d(pl[0], pl[1], pl[2], gAlpha); glVertex2d(px, rimY + 66);
    glEnd();
    roundRect(px - 11, FLOOR_Y + 46, 22, 70, 6, bt, bb);                       // pole padding
    // arms to the board
    col(0.35, 0.37, 0.42); glLineWidth(5); line(px, rimY + 62, bx + 8, rimY + 50); glLineWidth(3); line(px, rimY + 20, bx + 8, rimY + 44); glLineWidth(1);
    col(0.25, 0.27, 0.3); fillRect(bx + 8, rimY + 20, 6, 36);
    // backboard seen edge-on (glass)
    col(0.75, 0.88, 0.98, 0.6); fillRect(bx, rimY - 18, 8, 90);
    col(1, 1, 1, 0.8); fillRect(bx + 1, rimY - 16, 2, 86);
    col(0.82, 0.84, 0.88); fillRect(bx - 1, rimY + 68, 10, 4); fillRect(bx - 1, rimY - 18, 10, 4);
    col(0.08, 0.08, 0.1); fillRect(bx - 2, rimY - 24, 12, 7);                   // bottom padding
    // flange + back half of the rim
    col(0.3, 0.3, 0.33); fillRect(h.rx - 1, rimY - 7, bx - h.rx + 1, 8);
    col(0.75, 0.25, 0.03); glLineWidth(5); line(h.lx, rimY, h.rx, rimY); glLineWidth(1);
}
static void drawRimFront(const Hoop& h) {
    col(0.98, 0.42, 0.06); glLineWidth(4); line(h.lx, h.rimY + 0.5, h.rx, h.rimY + 0.5); glLineWidth(1);
    col(1.0, 0.7, 0.4); line(h.lx, h.rimY + 2, h.rx, h.rimY + 2);
    colv(INK); fillCircle(h.lx, h.rimY, RIM_R + 2.2, 14);
    col(1.0, 0.45, 0.08); fillCircle(h.lx, h.rimY, RIM_R + 1.0, 14);
    col(1.0, 0.8, 0.55); fillCircle(h.lx - 1, h.rimY + 1.2, 1.4, 8);
}
static void drawNet(double shiftY) {
    glPushMatrix(); glTranslated(0, shiftY, 0);
    glLineWidth(1.5f);
    glBegin(GL_LINES);
    for (int j = 0; j + 1 < NY; j++)
        for (int i = 0; i + 1 < NX; i++) {
            double sh = 0.98 - 0.06 * j; col(sh, sh, sh, 0.95);
            glVertex2d(net[j][i].x, net[j][i].y); glVertex2d(net[j + 1][i + 1].x, net[j + 1][i + 1].y);
            glVertex2d(net[j][i + 1].x, net[j][i + 1].y); glVertex2d(net[j + 1][i].x, net[j + 1][i].y);
        }
    for (int j = 0; j < NY; j += NY - 1) { glVertex2d(net[j][0].x, net[j][0].y); glVertex2d(net[j + 0][NX - 1].x, net[j][NX - 1].y); }
    glVertex2d(net[0][0].x, net[0][0].y); glVertex2d(net[NY - 1][0].x, net[NY - 1][0].y);
    glVertex2d(net[0][NX - 1].x, net[0][NX - 1].y); glVertex2d(net[NY - 1][NX - 1].x, net[NY - 1][NX - 1].y);
    glEnd();
    glLineWidth(1.0f);
    glPopMatrix();
}

static void drawKeyAndSpots(const Hoop& h) {
    // painted key in perspective under the hoop
    double fx0 = h.bx - 190, fx1 = h.bx + 14, skew = 46, yf = FLOOR_Y - 3, yn = 24;
    col(0.12, 0.3, 0.75, 0.5);
    glBegin(GL_QUADS); glVertex2d(fx0, yf); glVertex2d(fx1, yf); glVertex2d(fx1 - skew, yn); glVertex2d(fx0 - skew, yn); glEnd();
    col(1, 1, 1, 0.9); glLineWidth(2.5f);
    glBegin(GL_LINE_STRIP); glVertex2d(fx1, yf); glVertex2d(fx0, yf); glVertex2d(fx0 - skew, yn); glVertex2d(fx1 - skew, yn); glEnd();
    glLineWidth(1.0f);
    // shooting spots
    for (int i = 0; i < 3; i++) {
        double sx = LV[level].spots[i];
        bool sel = i == spot;
        double pulse = sel ? 0.75 + 0.25 * sin(clockT * 5) : 0.5;
        if (sel) col(1.0, 0.72, 0.12, pulse); else col(1, 1, 1, pulse);
        glLineWidth(3); glBegin(GL_LINE_LOOP); for (int k = 0; k < 32; k++) glVertex2d(sx + 17 * cos(2 * PI * k / 32), 64 + 5.5 * sin(2 * PI * k / 32)); glEnd(); glLineWidth(1);
        char b[2] = {(char)('1' + i), 0};
        glPushMatrix(); glTranslated(sx, 38, 0); glLineWidth(2.2f); strokeCentered(b, 16); glPopMatrix(); glLineWidth(1);
    }
}

static void drawPreview(const Hoop& h) {
    double ea = PREV_ERR_ANG[spot] * sin(angleDeg * 0.9 + power * 0.37);
    double ep = PREV_ERR_PWR[spot] * cos(angleDeg * 0.5 + power * 0.61);
    Ball b = launchBall(angleDeg + ea, std::max(0.0, std::min(100.0, power + ep)));
    Shot f;
    int steps = (int)(PREVIEW_TIME / DT), every = 14;
    for (int s = 1; s <= steps; s++) {
        stepBall(b, f, DT, h);
        if (s % every == 0) {
            double a = 1.0 - (double)s / steps * 0.75;
            col(1.0, 1.0, 1.0, a * 0.45); fillCircle(b.x, b.y, 4.6, 12);
            col(0.0, 0.0, 0.0, a); fillCircle(b.x, b.y, 3.2, 10);
        }
    }
}

static bool replayActive() { return replaying && !lastShot.empty(); }
static int replayIndex() { return replayActive() ? std::min((int)replayT, (int)lastShot.size() - 1) : 0; }

// everything that moves; also drawn mirrored for the floor reflection
static void drawActors(const Hoop& h, double netShift, bool withNet) {
    drawHoop(h);
    // defender (faces the shooter)
    drawAthlete(def.x, def.jy, true, DEFENDER, makePose((def.armed || def.air) ? P_BLOCK : P_GUARD, 0, 0));
    // shooter
    PoseMode pm = P_HOLD; double jy = 0;
    if (inFlight || (replayActive() && state == ST_PLAY)) { pm = P_SHOOT; if (shootAnim < 0.6) jy = 16 * sin(PI * shootAnim / 0.6); }
    if (state == ST_OVER || state == ST_WIN || state == ST_CLEAR) pm = P_IDLE;
    drawAthlete(playerX(), jy, false, SHOOTER, makePose(pm, shootAnim, angleDeg));
    // ball
    if (replayActive()) { const Frame& f = lastShot[replayIndex()]; drawBall(f.x, f.y, f.ang); }
    else if (inFlight) drawBall(ball.x, ball.y, ball.ang);
    else if (state == ST_PLAY || state == ST_MENU || state == ST_PAUSE) drawBall(playerX() + REL_X, FLOOR_Y + REL_Y, 0);
    if (withNet) drawNet(netShift);
    drawRimFront(h);
}

static void drawScene() {
    glCallList(bgList);
    glCallList(floorList);
    bool rp = replayActive();
    int ri = replayIndex();
    double useDy = rp ? lastShot[ri].dy : hoopDy;
    Hoop h = getHoop(useDy);
    drawKeyAndSpots(h);

    // reflection in the glossy floor
    gAlpha = 0.2;
    glPushMatrix(); glTranslated(0, 2 * FLOOR_Y, 0); glScaled(1, -1, 1);
    drawActors(h, useDy - hoopDy, false);
    glPopMatrix();
    gAlpha = 1.0;
    // sunbeams from the windows (additive)
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    for (int i = 0; i < 4; i++) {
        double x = 48 + i * 132;
        glBegin(GL_QUADS);
        glColor4d(1.0, 0.95, 0.8, 0.09); glVertex2d(x, 440); glVertex2d(x + 98, 440);
        glColor4d(1.0, 0.95, 0.8, 0.0); glVertex2d(x + 98 + 170, FLOOR_Y); glVertex2d(x + 170, FLOOR_Y);
        glEnd();
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    // soft contact shadows
    const float sh[4] = {0.15f, 0.08f, 0.03f, 0.45f};
    softEllipse(playerX() + 2, FLOOR_Y + 1, 26, 6, sh);
    softEllipse(def.x, FLOOR_Y + 1, 30 - std::min(def.jy, 60.0) * 0.15, 6, sh);
    double bx = rp ? lastShot[ri].x : (inFlight ? ball.x : -100), by = rp ? lastShot[ri].y : (inFlight ? ball.y : 0);
    if (bx > -50) { const float bs[4] = {0.15f, 0.08f, 0.03f, (float)std::max(0.08, 0.45 - (by - FLOOR_Y) * 0.0015)}; softEllipse(bx, FLOOR_Y + 1, 12 + (by - FLOOR_Y) * 0.03, 3.5, bs); }
    const float hs[4] = {0.15f, 0.08f, 0.03f, 0.35f}; softEllipse(h.bx + 52, FLOOR_Y - 2, 50, 7, hs);

    drawActors(h, useDy - hoopDy, true);

    if (rp) {                                                 // replay trail
        glLineWidth(3); glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= ri; i++) { double a = 0.15 + 0.85 * i / (double)(ri + 1); col(1.0, 0.6, 0.1, a); glVertex2d(lastShot[i].x, lastShot[i].y); }
        glEnd(); glLineWidth(1);
    }
    if (previewOn && state == ST_PLAY && !inFlight && !rp) drawPreview(h);
    if (inFlight && !rp && rec.size() > 1) {                  // glowing streak behind the ball
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        int n = (int)rec.size(), first = std::max(0, n - 20);
        for (int pass = 0; pass < 2; pass++) {
            glLineWidth(pass ? 3.5f : 10.0f); glBegin(GL_LINE_STRIP);
            for (int i = first; i < n; i++) {
                double a = (i - first + 1) / (double)(n - first + 1);
                if (pass) col(1.0, 0.95, 0.8, a * 0.8); else col(1.0, 0.5, 0.1, a * 0.35);
                glVertex2d(rec[i].x, rec[i].y);
            }
            glVertex2d(ball.x, ball.y); glEnd();
        }
        glLineWidth(1); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    // confetti
    glBegin(GL_QUADS);
    for (const auto& p : confetti) {
        double a = std::min(1.0, p.life), r = p.rot * PI / 180, c = cos(r) * 3.2, s = sin(r) * 3.2 * (0.4 + 0.6 * fabs(cos(r * 1.7)));
        col(p.c[0], p.c[1], p.c[2], a);
        glVertex2d(p.x - c, p.y - s); glVertex2d(p.x + s * 0.5, p.y - c * 0.5); glVertex2d(p.x + c, p.y + s); glVertex2d(p.x - s * 0.5, p.y + c * 0.5);
    }
    glEnd();
}

// ======================================================================
//  HUD
// ======================================================================
static void drawHUD() {
    char b[128];
    static const float white[3] = {1, 1, 1}, amber[3] = {1.0f, 0.72f, 0.15f}, red[3] = {1.0f, 0.3f, 0.25f};
    // scoreboard
    double sx = 262, sy = 532, sw = 276, sh = 62;
    panel(sx, sy, sw, sh, 10);
    col(1, 1, 1, 0.15); line(sx + 80, sy + 8, sx + 80, sy + sh - 8); line(sx + 196, sy + 8, sx + 196, sy + sh - 8);
    col(0.7, 0.75, 0.92); textC(sx + 40, sy + sh - 16, "SCORE", GLUT_BITMAP_HELVETICA_10);
    snprintf(b, sizeof b, "%d", score); bigText(sx + 40, sy + 10, 26, b, white, 2.6f);
    {
        const float lt[4] = {0, 0, 0, 0.9f}; roundRect(sx + 88, sy + 7, 100, sh - 14, 6, lt, lt);
        int tl = (int)ceil(std::max(0.0, timeLeft));
        snprintf(b, sizeof b, "%d:%02d", tl / 60, tl % 60);
        bool low = timeLeft < 10 && state == ST_PLAY;
        bigText(sx + 138, sy + 18, 28, b, low ? red : amber, 3.0f, GLUT_STROKE_MONO_ROMAN, low ? 0.55 + 0.45 * fabs(sin(clockT * 6)) : 1.0);
    }
    col(0.7, 0.75, 0.92); textC(sx + 236, sy + sh - 16, "LEVEL", GLUT_BITMAP_HELVETICA_10);
    snprintf(b, sizeof b, "%d/5", level + 1); bigText(sx + 236, sy + 24, 17, b, white, 2.2f);
    {
        double gx = sx + 206, gy = sy + 9, gw = 60, gh = 9, f = std::min(1.0, levelScore / (double)LV[level].target);
        const float bg[4] = {0.15f, 0.17f, 0.3f, 1}; roundRect(gx, gy, gw, gh, 4.5, bg, bg);
        if (f > 0) { const float ft[4] = {1.0f, 0.78f, 0.3f, 1}, fb[4] = {0.95f, 0.45f, 0.08f, 1}; roundRect(gx, gy, std::max(9.0, gw * f), gh, 4.5, ft, fb); }
    }
    {   // stats pill
        const float t[4] = {0.04f, 0.05f, 0.12f, 0.8f};
        snprintf(b, sizeof b, "GOAL %d/%d    STREAK %d    BEST %d", levelScore, LV[level].target, streak, best);
        int w = textW(b, GLUT_BITMAP_HELVETICA_10) + 26; roundRect(400 - w / 2.0, 510, w, 17, 8.5, t, t);
        if (streak >= 3) col(1.0, 0.65, 0.2); else col(0.88, 0.9, 1.0);
        textC(400, 515, b, GLUT_BITMAP_HELVETICA_10);
    }
    // angle gauge (top left)
    double ax = 8, ay = 498, aw = 196, ah = 96;
    panel(ax, ay, aw, ah);
    double cx = ax + 14, cy = ay + 12, R = 74;
    glLineWidth(7); glBegin(GL_LINE_STRIP);
    for (int i = 0; i <= 30; i++) { double a = i * 3 * PI / 180, k = i / 30.0; glColor4d(0.3 + 0.7 * k, 0.65 - 0.2 * k, 1.0 - 0.8 * k, 0.35); glVertex2d(cx + R * cos(a), cy + R * sin(a)); }
    glEnd(); glLineWidth(1);
    col(1, 1, 1, 0.5); glBegin(GL_LINES);
    for (int d = 0; d <= 90; d += 15) { double a = d * PI / 180; glVertex2d(cx + (R - 9) * cos(a), cy + (R - 9) * sin(a)); glVertex2d(cx + (R + 5) * cos(a), cy + (R + 5) * sin(a)); }
    glEnd();
    { double a = angleDeg * PI / 180; col(1.0, 0.65, 0.15); glLineWidth(3.5f); line(cx, cy, cx + (R + 3) * cos(a), cy + (R + 3) * sin(a)); glLineWidth(1); fillCircle(cx, cy, 5, 12); }
    col(0.7, 0.75, 0.92); text(ax + 110, ay + ah - 20, "ANGLE", GLUT_BITMAP_HELVETICA_10);
    snprintf(b, sizeof b, "%d", (int)(angleDeg + 0.5)); bigText(ax + 142, ay + ah - 52, 24, b, white, 2.6f);
    snprintf(b, sizeof b, "SPOT %d  %s", spot + 1, previewOn ? "PREVIEW" : "NO PREV +1");
    col(0.85, 0.88, 1.0); text(ax + 100, ay + 14, b, GLUT_BITMAP_HELVETICA_10);
    // power (top right)
    double px = 596, py = 540, pw = 196, ph = 54;
    panel(px, py, pw, ph);
    col(0.7, 0.75, 0.92); text(px + 12, py + ph - 18, "POWER", GLUT_BITMAP_HELVETICA_10);
    snprintf(b, sizeof b, "%d%%", (int)(power + 0.5)); col(1, 1, 1); text(px + pw - 12 - textW(b, GLUT_BITMAP_HELVETICA_12), py + ph - 19, b, GLUT_BITMAP_HELVETICA_12);
    {
        double bx = px + 12, by = py + 10, bw = pw - 24, bh = 16;
        const float bg[4] = {0.12f, 0.14f, 0.25f, 1}; roundRect(bx, by, bw, bh, 6, bg, bg);
        double fw = (bw - 4) * power / 100.0;
        if (fw > 1) {
            glBegin(GL_QUAD_STRIP);
            for (int i = 0; i <= 10; i++) {
                double k = i / 10.0, xx = bx + 2 + fw * k, pk = power / 100.0 * k;
                glColor4d(std::min(1.0, 0.2 + 1.6 * pk), std::min(1.0, 1.7 - 1.5 * pk), 0.2, 1);
                glVertex2d(xx, by + 2); glVertex2d(xx, by + bh - 2);
            }
            glEnd();
        }
        col(1, 1, 1, 0.3); glBegin(GL_LINES); for (int i = 1; i < 10; i++) { double xx = bx + bw * i / 10.0; glVertex2d(xx, by + bh); glVertex2d(xx, by + bh + 4); } glEnd();
    }
    // controls hint
    {
        const float t[4] = {0.05f, 0.04f, 0.08f, 0.6f};
        char hh[160];
        snprintf(hh, sizeof hh, "UP/DOWN angle   LEFT/RIGHT power   SPACE shoot   1-3 spot   T preview   M cinema: %s   V replay   P pause   R restart", cineOn ? "ON" : "OFF");
        int w = textW(hh, GLUT_BITMAP_HELVETICA_10) + 24; roundRect(400 - w / 2.0, 3, w, 16, 8, t, t);
        col(1, 1, 1, 0.92); textC(400, 7, hh, GLUT_BITMAP_HELVETICA_10);
    }
    // big message
    if (msgTimer > 0 && state == ST_PLAY) {
        double age = 1.8 - msgTimer, s = 1.0 + 0.5 * exp(-age * 9.0), a = std::min(1.0, msgTimer / 0.4);
        glPushMatrix(); glTranslated(400, 446, 0); glScaled(s, s, 1);
        bigText(0, 0, 40, msg, msgCol, 4.5f, GLUT_STROKE_ROMAN, a);
        glPopMatrix();
    }
    if (replayActive()) {
        const float t[4] = {0.78f, 0.08f, 0.1f, 0.92f};
        roundRect(330, 482, 140, 22, 11, t, t);
        if (fmod(clockT, 1.0) < 0.6) { col(1, 1, 1); fillCircle(346, 493, 4.5, 12); }
        col(1, 1, 1); text(358, 488, "REPLAY  x0.25", GLUT_BITMAP_HELVETICA_12);
    }
}

static void drawOverlay() {
    static const float orange[3] = {1.0f, 0.6f, 0.15f}, white[3] = {1, 1, 1}, green[3] = {0.4f, 1.0f, 0.5f}, gold[3] = {1.0f, 0.85f, 0.25f}, red[3] = {1.0f, 0.35f, 0.3f};
    if (state == ST_MENU) {
        const float shade[4] = {0.02f, 0.02f, 0.06f, 0.45f}; roundRect(-5, -5, W + 10, H + 10, 1, shade, shade);
        double pw = 500, ph = 380, px = 150, py = 95;
        panel(px, py, pw, ph, 16);
        bigText(400, py + ph - 62, 40, "BASKETBALL SHOTS", orange, 4.0f);
        col(0.85, 0.88, 1.0); textC(400, py + ph - 90, "Set the angle and power, then sink it!", GLUT_BITMAP_HELVETICA_12);
        const char* l[][2] = {{"UP / DOWN", "angle"}, {"LEFT / RIGHT", "power"}, {"SPACE", "shoot"}, {"1 / 2 / 3", "shooting spot"},
                              {"T", "trajectory preview"}, {"V", "slow-motion replay"}, {"P", "pause"}, {"R", "restart"},
                              {"M", "cinematic shot camera"}};
        for (int i = 0; i < 9; i++) {
            double x = px + 50 + (i % 2) * 220, y = py + ph - 135 - (i / 2) * 32;
            const float kt[4] = {0.22f, 0.26f, 0.44f, 1}; roundRect(x - 7, y - 7, textW(l[i][0], GLUT_BITMAP_HELVETICA_12) + 14, 22, 6, kt, kt);
            col(1, 0.8, 0.4); text(x, y, l[i][0], GLUT_BITMAP_HELVETICA_12);
            col(0.92, 0.94, 1.0); text(x + textW(l[i][0], GLUT_BITMAP_HELVETICA_12) + 16, y, l[i][1], GLUT_BITMAP_HELVETICA_12);
        }
        col(0.8, 0.83, 0.95);
        textC(400, py + 92, "Swish 3  -  Bank 2  -  Rim-in 1   (+1 far spot, +1 no preview, +1 streak)", GLUT_BITMAP_HELVETICA_10);
        textC(400, py + 74, "5 levels. Shoot over the defender and reach the goal before time runs out.", GLUT_BITMAP_HELVETICA_10);
        bigText(400, py + 26, 22, "PRESS SPACE TO START", gold, 2.6f, GLUT_STROKE_ROMAN, 0.55 + 0.45 * fabs(sin(clockT * 3)));
    } else if (state == ST_PAUSE) {
        const float shade[4] = {0.02f, 0.02f, 0.06f, 0.5f}; roundRect(-5, -5, W + 10, H + 10, 1, shade, shade);
        panel(250, 240, 300, 120, 16);
        bigText(400, 300, 36, "PAUSED", white, 4.0f);
        col(0.85, 0.88, 1.0); textC(400, 262, "Press P to continue", GLUT_BITMAP_HELVETICA_12);
    } else if (state == ST_CLEAR || state == ST_OVER || state == ST_WIN) {
        double pw = 400, ph = 370, px = 30, py = 120;
        panel(px, py, pw, ph, 16);
        if (state == ST_CLEAR) bigText(px + pw / 2, py + ph - 58, 32, "LEVEL CLEARED", green, 4.0f);
        else if (state == ST_WIN) bigText(px + pw / 2, py + ph - 58, 32, "CHAMPION!", gold, 4.0f);
        else bigText(px + pw / 2, py + ph - 58, 32, "GAME OVER", red, 4.0f);
        const char* lab[6] = {"LEVEL", "SCORE", "BEST", "ACCURACY", "SWISH / BANK / RIM", "BLOCKED / STREAK"};
        char val[6][48];
        snprintf(val[0], 48, "%d / 5", level + 1); snprintf(val[1], 48, "%d", score); snprintf(val[2], 48, "%d", best);
        snprintf(val[3], 48, "%d%%  (%d/%d)", shots ? made * 100 / shots : 0, made, shots);
        snprintf(val[4], 48, "%d / %d / %d", nSwish, nBank, nRim); snprintf(val[5], 48, "%d / %d", nBlock, bestStreak);
        for (int i = 0; i < 6; i++) {
            double y = py + ph - 110 - i * 34;
            const float rt[4] = {1, 1, 1, (i % 2) ? 0.0f : 0.06f}; roundRect(px + 20, y - 10, pw - 40, 30, 7, rt, rt);
            col(0.7, 0.75, 0.92); text(px + 34, y, lab[i], GLUT_BITMAP_HELVETICA_12);
            col(1, 1, 1); text(px + pw - 34 - textW(val[i], GLUT_BITMAP_HELVETICA_18), y - 2, val[i], GLUT_BITMAP_HELVETICA_18);
        }
        if (score >= best && score > 0) bigText(px + pw / 2, py + 58, 18, "NEW BEST SCORE!", gold, 2.2f);
        col(1, 0.85, 0.4); textC(px + pw / 2, py + 22, state == ST_CLEAR ? "SPACE - next level      R - restart" : "SPACE / R - play again", GLUT_BITMAP_HELVETICA_12);
    }
}

// ======================================================================
//  GLUT CALLBACKS
// ======================================================================
// Motion blur by frame feedback: blend the previous (already blurred) frame over this one,
// then keep the result for the next frame. Plain OpenGL 1.1, no shaders or accumulation buffer.
static void motionBlur() {
    if (blurAmt < 0.02) { blurValid = false; return; }
    if (!blurTex || blurTW < vpW || blurTH < vpH) {
        blurTW = 1; while (blurTW < vpW) blurTW <<= 1;
        blurTH = 1; while (blurTH < vpH) blurTH <<= 1;
        if (!blurTex) glGenTextures(1, &blurTex);
        glBindTexture(GL_TEXTURE_2D, blurTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, blurTW, blurTH, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
        blurValid = false;
    }
    glBindTexture(GL_TEXTURE_2D, blurTex);
    if (blurValid) {
        double u = vpW / (double)blurTW, v = vpH / (double)blurTH;
        glEnable(GL_TEXTURE_2D); glColor4d(1, 1, 1, blurAmt);
        glBegin(GL_QUADS);
        glTexCoord2d(0, 0); glVertex2d(0, 0); glTexCoord2d(u, 0); glVertex2d(W, 0);
        glTexCoord2d(u, v); glVertex2d(W, H); glTexCoord2d(0, v); glVertex2d(0, H);
        glEnd(); glDisable(GL_TEXTURE_2D);
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vpX, vpY, vpW, vpH);
    blurValid = true;
}
// letterbox bars, vignette, slow-motion tag and the white flash on a basket
static void drawCinematic() {
    if (barsA > 0.01) {
        double cx = W / 2.0, cy = H / 2.0, a = 0.5 * barsA;
        glBegin(GL_TRIANGLE_STRIP);
        for (int k = 0; k <= 48; k++) {
            double ang = 2 * PI * k / 48, c = cos(ang), sn = sin(ang);
            double m = std::min(c != 0 ? fabs(cx / c) : 1e9, sn != 0 ? fabs(cy / sn) : 1e9) * 1.01;
            glColor4d(0, 0, 0, 0); glVertex2d(cx + c * cx * 0.72, cy + sn * cy * 0.72);
            glColor4d(0, 0, 0, a); glVertex2d(cx + c * m, cy + sn * m);
        }
        glEnd();
        double bh = 42 * barsA;
        glColor4d(0, 0, 0, 1);
        glBegin(GL_QUADS);
        glVertex2d(0, 0); glVertex2d(W, 0); glVertex2d(W, bh); glVertex2d(0, bh);
        glVertex2d(0, H - bh); glVertex2d(W, H - bh); glVertex2d(W, H); glVertex2d(0, H);
        glEnd();
    }
    if (timeScale < 0.8 && inFlight) { col(1.0, 0.8, 0.25, (0.8 - timeScale) * 2.0); textC(400, 42 * barsA + 26, "SLOW MOTION", GLUT_BITMAP_HELVETICA_12); }
    if (flashA > 0.01) {
        glColor4d(1, 1, 0.95, flashA);
        glBegin(GL_QUADS); glVertex2d(0, 0); glVertex2d(W, 0); glVertex2d(W, H); glVertex2d(0, H); glEnd();
    }
}

static void display() {
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH); glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
    glEnable(GL_MULTISAMPLE);
    // world drawn through the cinematic camera (zoom, pan, tilt, shake)
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    double sx = shakeAmp * sin(shakeT * 53.0), sy = shakeAmp * sin(shakeT * 41.0 + 1.3);
    glTranslated(400 + sx, 300 + sy, 0); glRotated(camRot, 0, 0, 1); glScaled(camZ, camZ, 1); glTranslated(-camX, -camY, 0);
    drawScene();
    glLoadIdentity();
    motionBlur();
    drawCinematic();
    drawHUD();
    drawOverlay();
    glutSwapBuffers();
}

static void reshape(int w, int h) {
    winW = w; winH = h;
    double s = std::min(w / (double)W, h / (double)H);
    int vw = (int)(W * s), vh = (int)(H * s);
    vpX = (w - vw) / 2; vpY = (h - vh) / 2; vpW = std::max(vw, 1); vpH = std::max(vh, 1); blurValid = false;
    glViewport(vpX, vpY, vpW, vpH);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); gluOrtho2D(0, W, 0, H);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
}

static void tick(int) {
    int now = glutGet(GLUT_ELAPSED_TIME);
    double dt = (now - lastMs) / 1000.0; lastMs = now;
    if (dt > 0.05) dt = 0.05;
    clockT += dt;
    if (demo) {                                               // --demo: autoplay for screenshots
        demoT += dt;
        if (state == ST_MENU && demoT > 1.0) startGame();
        if (state == ST_PLAY && !inFlight && !replaying && demoT > 2.5 && shots == 0) {
            bool found = false;
            for (int a = 45; a <= 70 && !found; a++) for (int p = 0; p <= 100 && !found; p++) {
                Ball bb = launchBall(a, p); Shot f; Hoop hh = getHoop(0);
                for (int s = 0; s < 240 * 5 && !f.scored && bb.y > FLOOR_Y + BALL_R + 1; s++) stepBall(bb, f, DT, hh);
                if (f.scored && !f.rim && !f.board) { angleDeg = a; power = p; found = true; }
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
    case 'p': case 'P':
        if (state == ST_PLAY) state = ST_PAUSE; else if (state == ST_PAUSE) state = ST_PLAY;
        break;
    case 'r': case 'R': startGame(); break;
    case 't': case 'T': previewOn = !previewOn; break;
    case 'm': case 'M': cineOn = !cineOn; break;
    case 'v': case 'V':
        if (state == ST_PLAY) { if (replaying) replaying = false; else if (!inFlight) startReplay(); }
        break;
    case '1': case '2': case '3':
        if (!inFlight && (state == ST_PLAY || state == ST_MENU)) {
            spot = k - '1'; def.x = playerX() + 150;
        }
        break;
    }
}

static void special(int k, int, int) {
    if (k == GLUT_KEY_UP) keyUp = true; else if (k == GLUT_KEY_DOWN) keyDown = true;
    else if (k == GLUT_KEY_LEFT) keyLeft = true; else if (k == GLUT_KEY_RIGHT) keyRight = true;
}
static void specialUp(int k, int, int) {
    if (k == GLUT_KEY_UP) keyUp = false; else if (k == GLUT_KEY_DOWN) keyDown = false;
    else if (k == GLUT_KEY_LEFT) keyLeft = false; else if (k == GLUT_KEY_RIGHT) keyRight = false;
}

#ifdef SELFTEST
int main() {   // headless physics check: brute-force which angle/power score
    for (int L = 0; L < 5; L++) for (int sp = 0; sp < 3; sp++) {
        level = L; spot = sp; int cnt = 0, sw = 0, bk = 0, rm = 0; double fa = 0, fp = 0;
        for (int a = 20; a <= 80; a += 2) for (int p = 0; p <= 100; p += 2) {
            Ball b = launchBall(a, p); Shot f; Hoop h = getHoop(0);
            for (int s = 0; s < 240 * 6 && !f.scored && b.y > FLOOR_Y + BALL_R + 1; s++) stepBall(b, f, DT, h);
            if (f.scored) { cnt++; if (f.rim) rm++; else if (f.board) bk++; else sw++; fa = a; fp = p; }
        }
        printf("L%d spot%d: %d scoring combos (swish %d bank %d rim %d) e.g. angle %.0f power %.0f\n", L + 1, sp + 1, cnt, sw, bk, rm, fa, fp);
    }
    return 0;
}
#else
int main(int argc, char** argv) {
    glutInit(&argc, argv);
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--demo")) demo = true;
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_MULTISAMPLE);
    glutInitWindowSize(winW, winH);
    glutCreateWindow("Basketball Shots");
    glutIgnoreKeyRepeat(1);
    loadBest();
    buildBackground();
    srand(2024);
    startLevel(0);
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutSpecialFunc(special);
    glutSpecialUpFunc(specialUp);
    lastMs = glutGet(GLUT_ELAPSED_TIME);
    glutTimerFunc(8, tick, 0);
    glutMainLoop();
    return 0;
}
#endif
