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
enum State { ST_MENU, ST_PLAY, ST_PAUSE, ST_CLEAR, ST_OVER, ST_WIN };
enum Kind { K_SWISH, K_BANK, K_RIMIN };

// ------------------------------------------------------------- game globals
static State  state = ST_MENU;
static int    level = 0, spot = 0;
static double angleDeg = 50, power = 55;
static bool   previewOn = true;
static double timeLeft = 60, hoopT = 0, hoopDy = 0;
static int    score = 0, levelScore = 0, streak = 0, bestStreak = 0, best = 0;
static int    shots = 0, made = 0, nSwish = 0, nBank = 0, nRim = 0, nBlock = 0;
static bool   keyUp = false, keyDown = false, keyLeft = false, keyRight = false;

static Ball   ball;
static Shot   shot;
static bool   inFlight = false;
static double shotTime = 0;
static int    stepCount = 0;
static std::vector<Frame> rec, lastShot;
static bool   replaying = false;
static double replayT = 0;

static std::string msg;
static double msgTimer = 0;
static float  msgCol[3] = {1, 1, 1};
static double accum = 0;
static int    lastMs = 0;
static int    winW = W, winH = H;

// net (Verlet spring-mass chain)
static const int NX = 5, NY = 5;
static const double NET_SEG = 10.0;
struct NetPt { double x, y, px, py; };
static NetPt net[NY][NX];

// defender
struct Defender { double x = 400, jy = 0, vy = 0, timer = 0; bool air = false, armed = false; };
static Defender def;

// ------------------------------------------------------------------ helpers
static double playerX() { return LV[level].spots[spot]; }

static Hoop getHoop(double dy) {
    Hoop h;
    h.bx = LV[level].hoopX;
    h.rimY = LV[level].rimY + dy;
    h.rx = h.bx - RIM_R - 1.0;
    h.lx = h.rx - RIM_W;
    return h;
}

static void setMsg(const std::string& s, float r, float g, float b, double t = 1.6) {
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
static double netRowW(int j) { return RIM_W * (1.0 - 0.4 * j / (NY - 1)); }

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
    double top = FLOOR_Y + def.jy + 125;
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
    b.x = playerX() + 18; b.y = FLOOR_Y + 80;
    b.vx = v * cos(a); b.vy = v * sin(a);
    b.w = BACKSPIN; b.ang = 0;
    return b;
}

static void startLevel(int n) {
    level = n;
    const Level& L = LV[n];
    timeLeft = L.time; levelScore = 0; hoopT = 0; hoopDy = 0;
    streak = 0; inFlight = false; replaying = false;
    lastShot.clear(); rec.clear();
    netInit(getHoop(0));
    def = Defender(); def.x = playerX() + 150;
    msgTimer = 0; accum = 0;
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
    double e1 = sin(angleDeg * 0.9 + power * 0.37);   // (only the preview is inexact)
    (void)e1;
    ball = launchBall(angleDeg, power);
    shot = Shot();
    inFlight = true; shotTime = 0; stepCount = 0;
    rec.clear();
    shots++;
    def.armed = true; def.timer = LV[level].react;
}

static void onScore() {
    Kind k;
    if (shot.rim) k = K_RIMIN;
    else if (shot.board) k = K_BANK;
    else k = K_SWISH;
    int pts = 0; std::string name;
    if (k == K_SWISH) { pts = PTS_SWISH; name = "SWISH!"; nSwish++; }
    else if (k == K_BANK) { pts = PTS_BANK; name = "BANK SHOT!"; nBank++; }
    else { pts = PTS_RIMIN; name = "RIM-IN!"; nRim++; }
    if (spot == 2) pts += BONUS_FAR;
    if (!previewOn) pts += BONUS_NOPREVIEW;
    streak++; if (streak > bestStreak) bestStreak = streak;
    if (streak >= 3) pts += 1;                            // hot-streak bonus
    made++; levelScore += pts; score += pts;
    if (score > best) best = score;
    char buf[64]; snprintf(buf, sizeof buf, "%s +%d", name.c_str(), pts);
    setMsg(buf, 1.0f, 0.95f, 0.3f);
}

static void endShot() {
    inFlight = false;
    if (rec.size() > 2) lastShot = rec;
    if (!shot.scored) {
        streak = 0;
        if (shot.blocked) { nBlock++; setMsg("BLOCKED!", 1.0f, 0.4f, 0.3f); }
        else setMsg("MISS", 1.0f, 0.6f, 0.6f);
    }
    if (levelScore >= LV[level].target) endLevel(true);
}

static void flightStep(const Hoop& h) {
    stepBall(ball, shot, DT, h);
    int c = netStep(h, &ball);
    if (c > 0) { ball.vx *= exp(-5.0 * DT); ball.vy *= exp(-2.2 * DT); }
    if (defenderBlock(ball, shot)) {}
    shotTime += DT;
    if ((stepCount++ & 3) == 0) { Frame fr = {ball.x, ball.y, ball.ang, hoopDy}; rec.push_back(fr); }
    if (shot.justScored) { shot.justScored = false; onScore(); }

    double sp = sqrt(ball.vx * ball.vx + ball.vy * ball.vy);
    bool resting = ball.y <= FLOOR_Y + BALL_R + 0.5 && sp < 20;
    bool scoredLanded = shot.scored && ball.y <= FLOOR_Y + BALL_R + 0.5;
    if (shot.floorBounces >= 3 || resting || scoredLanded || ball.x > W + 40 || ball.x < -40 || shotTime > 7.0)
        endShot();
}

static void update(double dt) {
    if (msgTimer > 0) msgTimer -= dt;

    if (state == ST_PLAY && !inFlight && !replaying) {
        if (keyUp) angleDeg += 40 * dt;
        if (keyDown) angleDeg -= 40 * dt;
        if (keyRight) power += 45 * dt;
        if (keyLeft) power -= 45 * dt;
        angleDeg = std::max(10.0, std::min(85.0, angleDeg));
        power = std::max(0.0, std::min(100.0, power));
    }

    if (replaying) {
        replayT += dt * REPLAY_SPEED * 60.0;
        if (replayT >= (double)lastShot.size() + 20) {
            if (state == ST_PLAY) replaying = false; else replayT = 0;
        }
        return;
    }
    if (state != ST_PLAY) return;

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
//  DRAWING
// ======================================================================
static void col(double r, double g, double b, double a = 1.0) { glColor4d(r, g, b, a); }
static void fillRect(double x, double y, double w, double h) {
    glBegin(GL_QUADS); glVertex2d(x, y); glVertex2d(x + w, y); glVertex2d(x + w, y + h); glVertex2d(x, y + h); glEnd();
}
static void rectLine(double x, double y, double w, double h) {
    glBegin(GL_LINE_LOOP); glVertex2d(x, y); glVertex2d(x + w, y); glVertex2d(x + w, y + h); glVertex2d(x, y + h); glEnd();
}
static void fillCircle(double cx, double cy, double r, int n = 28) {
    glBegin(GL_TRIANGLE_FAN); glVertex2d(cx, cy);
    for (int i = 0; i <= n; i++) glVertex2d(cx + r * cos(2 * PI * i / n), cy + r * sin(2 * PI * i / n));
    glEnd();
}
static void ringCircle(double cx, double cy, double r, int n = 28) {
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < n; i++) glVertex2d(cx + r * cos(2 * PI * i / n), cy + r * sin(2 * PI * i / n));
    glEnd();
}
static void line(double x1, double y1, double x2, double y2) {
    glBegin(GL_LINES); glVertex2d(x1, y1); glVertex2d(x2, y2); glEnd();
}
static void text(double x, double y, const std::string& s, void* font = GLUT_BITMAP_HELVETICA_12) {
    glRasterPos2d(x, y);
    for (char c : s) glutBitmapCharacter(font, c);
}
static void textC(double cx, double y, const std::string& s, void* font = GLUT_BITMAP_HELVETICA_18) {
    int w = 0;
    for (char c : s) w += glutBitmapWidth(font, c);
    text(cx - w / 2.0, y, s, font);
}

static void drawBall(double x, double y, double ang) {
    glPushMatrix();
    glTranslated(x, y, 0); glRotated(ang * 180.0 / PI, 0, 0, 1);
    col(0.95, 0.5, 0.1); fillCircle(0, 0, BALL_R);
    col(0.05, 0.05, 0.05); glLineWidth(1.4f);
    line(-BALL_R, 0, BALL_R, 0); line(0, -BALL_R, 0, BALL_R);
    for (int s = -1; s <= 1; s += 2) {                       // two curved seams
        glBegin(GL_LINE_STRIP);
        for (double a = -1.3; a <= 1.3; a += 0.1) {
            double px = s * (1.5 * BALL_R) - s * BALL_R * cos(a), py = BALL_R * sin(a);
            if (px * px + py * py <= BALL_R * BALL_R + 0.2) glVertex2d(px, py);
        }
        glEnd();
    }
    ringCircle(0, 0, BALL_R);
    glLineWidth(1.0f);
    glPopMatrix();
}

static void drawPlayer() {
    double x = playerX(), f = FLOOR_Y;
    col(0.15, 0.15, 0.2); fillRect(x - 8, f, 6, 30); fillRect(x + 2, f, 6, 30);   // legs
    col(0.2, 0.45, 0.9); fillRect(x - 11, f + 30, 22, 38);                        // body
    col(0.95, 0.75, 0.55); fillCircle(x, f + 80, 13);                             // head
    double a = angleDeg * PI / 180.0;                                             // arm shows aim
    col(0.95, 0.75, 0.55); glLineWidth(4);
    line(x + 6, f + 62, x + 6 + 16 * cos(a), f + 62 + 16 * sin(a) + 4); glLineWidth(1);
}

static void drawDefender() {
    double x = def.x, f = FLOOR_Y + def.jy;
    col(0.1, 0.1, 0.1); fillRect(x - 9, f, 7, 32); fillRect(x + 2, f, 7, 32);
    col(0.85, 0.2, 0.2); fillRect(x - 13, f + 32, 26, 40);
    col(0.8, 0.6, 0.45); fillCircle(x, f + 84, 13);
    bool up = def.armed || def.air;
    glLineWidth(5); col(0.8, 0.6, 0.45);
    line(x - 12, f + 66, x - 18, f + (up ? 118 : 50));
    line(x + 12, f + 66, x + 18, f + (up ? 118 : 50));
    glLineWidth(1);
}

static void drawHoop(const Hoop& h, double dyShift) {
    // pole
    col(0.25, 0.25, 0.28); fillRect(h.bx + 8, FLOOR_Y, 7, h.rimY + 30 - FLOOR_Y);
    // backboard
    col(0.97, 0.97, 0.97); fillRect(h.bx, h.rimY - 18, 8, 90);
    col(0.1, 0.1, 0.1); rectLine(h.bx, h.rimY - 18, 8, 90);
    // bracket + rim
    col(1.0, 0.45, 0.05); glLineWidth(4);
    line(h.rx, h.rimY, h.lx, h.rimY); glLineWidth(1);
    fillCircle(h.rx, h.rimY, RIM_R + 0.5); fillCircle(h.lx, h.rimY, RIM_R + 0.5);
    (void)dyShift;
}

static void drawNet(double shiftY) {
    glPushMatrix(); glTranslated(0, shiftY, 0);
    col(1, 1, 1, 0.95); glLineWidth(1.3f);
    for (int j = 0; j < NY; j++) {
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i < NX; i++) glVertex2d(net[j][i].x, net[j][i].y);
        glEnd();
    }
    for (int i = 0; i < NX; i++) {
        glBegin(GL_LINE_STRIP);
        for (int j = 0; j < NY; j++) glVertex2d(net[j][i].x, net[j][i].y);
        glEnd();
    }
    for (int j = 0; j + 1 < NY; j++)                         // diagonal strands
        for (int i = 0; i + 1 < NX; i++) {
            line(net[j][i].x, net[j][i].y, net[j + 1][i + 1].x, net[j + 1][i + 1].y);
            line(net[j][i + 1].x, net[j][i + 1].y, net[j + 1][i].x, net[j + 1][i].y);
        }
    glLineWidth(1.0f);
    glPopMatrix();
}

static void drawPreview() {
    double ea = PREV_ERR_ANG[spot] * sin(angleDeg * 0.9 + power * 0.37);
    double ep = PREV_ERR_PWR[spot] * cos(angleDeg * 0.5 + power * 0.61);
    Ball b = launchBall(angleDeg + ea, std::max(0.0, std::min(100.0, power + ep)));
    Shot f; Hoop h = getHoop(hoopDy);
    int steps = (int)(PREVIEW_TIME / DT), every = 18, n = 0;
    for (int s = 1; s <= steps; s++) {
        stepBall(b, f, DT, h);
        if (s % every == 0) {
            double a = 1.0 - (double)s / steps * 0.7;
            col(0, 0, 0, a); fillCircle(b.x, b.y, 2.2, 10); n++;
        }
    }
}

static void drawScene() {
    // wall + floor
    col(0.93, 0.85, 0.68); fillRect(0, FLOOR_Y, W, H - FLOOR_Y);
    col(0.63, 0.39, 0.19); fillRect(0, 0, W, FLOOR_Y);
    col(0.45, 0.27, 0.12);
    for (int i = -2; i < 22; i++) line(i * 40.0, 0, i * 40.0 + 60, FLOOR_Y);
    line(0, FLOOR_Y, W, FLOOR_Y);

    // shooting spots
    for (int i = 0; i < 3; i++) {
        double sx = LV[level].spots[i];
        if (i == spot) col(1, 0.9, 0.2); else col(0.95, 0.9, 0.8);
        fillCircle(sx, 70, 7); col(0.1, 0.1, 0.1);
        char b[4]; snprintf(b, sizeof b, "%d", i + 1); text(sx - 3, 40, b);
    }

    bool rp = replaying && !lastShot.empty();
    int ri = 0;
    if (rp) ri = std::min((int)replayT, (int)lastShot.size() - 1);
    double useDy = rp ? lastShot[ri].dy : hoopDy;
    Hoop h = getHoop(useDy);
    drawHoop(h, 0);
    drawDefender();
    drawPlayer();

    // ball
    if (rp) {
        for (int i = 0; i <= ri; i += 3) { col(0.2, 0.2, 0.9, 0.6); fillCircle(lastShot[i].x, lastShot[i].y, 2.2, 8); }
        drawBall(lastShot[ri].x, lastShot[ri].y, lastShot[ri].ang);
    } else if (inFlight) drawBall(ball.x, ball.y, ball.ang);
    else if (state == ST_PLAY || state == ST_MENU || state == ST_PAUSE) drawBall(playerX() + 18, FLOOR_Y + 80, 0);

    drawNet(useDy - hoopDy);                                  // net drawn over the ball
    if (previewOn && state == ST_PLAY && !inFlight && !rp) drawPreview();

    if (msgTimer > 0 && state == ST_PLAY) {
        col(msgCol[0], msgCol[1], msgCol[2]);
        textC(W / 2.0, 440, msg, GLUT_BITMAP_TIMES_ROMAN_24);
    }
    if (rp) { col(0.8, 0.1, 0.1); textC(W / 2.0, 480, "SLOW-MOTION REPLAY  (V / Space to skip)", GLUT_BITMAP_HELVETICA_18); }
}

static void drawHUD() {
    col(0.1, 0.15, 0.45); fillRect(0, H - 52, W, 52);
    col(1, 1, 1);
    char b[128];
    snprintf(b, sizeof b, "SCORE %d  (goal %d/%d)", score, levelScore, LV[level].target);
    text(12, H - 20, b, GLUT_BITMAP_HELVETICA_18);
    snprintf(b, sizeof b, "TIME %02d", (int)ceil(std::max(0.0, timeLeft)));
    if (timeLeft < 10 && state == ST_PLAY) col(1, 0.4, 0.4);
    text(250, H - 20, b, GLUT_BITMAP_HELVETICA_18);
    col(1, 1, 1);
    snprintf(b, sizeof b, "LEVEL %d/5", level + 1); text(340, H - 20, b, GLUT_BITMAP_HELVETICA_18);
    snprintf(b, sizeof b, "ANGLE %d", (int)(angleDeg + 0.5)); text(450, H - 20, b, GLUT_BITMAP_HELVETICA_18);
    text(548, H - 20, "POWER", GLUT_BITMAP_HELVETICA_18);
    col(0.05, 0.05, 0.2); fillRect(630, H - 26, 150, 16);
    col(0.2 + 0.8 * power / 100, 0.9 - 0.7 * power / 100, 0.2); fillRect(631, H - 25, 148 * power / 100, 14);
    col(1, 1, 1); rectLine(630, H - 26, 150, 16);

    snprintf(b, sizeof b, "STREAK %d    BEST %d    SHOTS %d    MADE %d    PREVIEW %s",
             streak, best, shots, made, previewOn ? "ON" : "OFF (+1 bonus)");
    text(12, H - 42, b);
    col(1, 1, 1);
    text(8, 8, "UP/DOWN angle  LEFT/RIGHT power  SPACE shoot  1-3 spot  T preview  V replay  P pause  R restart");
}

static void panel(double x, double y, double w, double h) {
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    col(0, 0, 0, 0.78); fillRect(x, y, w, h);
    col(1, 1, 1); rectLine(x, y, w, h);
}

static void drawOverlay() {
    char b[128];
    double px = 20, pw = 440, py = 150, ph = 330;
    if (state == ST_MENU) {
        panel(px, py, pw, ph);
        col(1, 0.7, 0.2); textC(px + pw / 2, py + ph - 40, "BASKETBALL SHOTS", GLUT_BITMAP_TIMES_ROMAN_24);
        col(1, 1, 1);
        const char* l[] = {"Set the angle and power, then throw the ball into the hoop.",
                           "UP / DOWN  - angle", "LEFT / RIGHT  - power", "SPACE  - shoot",
                           "1 / 2 / 3  - change shooting spot (far = bonus)",
                           "T  - trajectory preview (turn off = bonus points)",
                           "V - slow-motion replay    P - pause    R - restart",
                           "Swish = 3, bank shot = 2, rim-in = 1  (+ bonuses)",
                           "Beware of the defender! Shoot higher to avoid blocks.",
                           "5 levels - reach the target score before time runs out."};
        for (int i = 0; i < 10; i++) text(px + 20, py + ph - 75 - i * 20, l[i]);
        col(1, 1, 0.3); textC(px + pw / 2, py + 18, "Press SPACE to start");
    } else if (state == ST_PAUSE) {
        panel(px, py + 100, pw, 100);
        col(1, 1, 1); textC(px + pw / 2, py + 160, "PAUSED", GLUT_BITMAP_TIMES_ROMAN_24);
        textC(px + pw / 2, py + 125, "Press P to continue");
    } else if (state == ST_CLEAR || state == ST_OVER || state == ST_WIN) {
        panel(px, py, pw, ph);
        if (state == ST_CLEAR) { col(0.4, 1, 0.4); textC(px + pw / 2, py + ph - 40, "LEVEL CLEARED!", GLUT_BITMAP_TIMES_ROMAN_24); }
        else if (state == ST_WIN) { col(1, 0.85, 0.2); textC(px + pw / 2, py + ph - 40, "YOU WIN!  ALL 5 LEVELS DONE", GLUT_BITMAP_TIMES_ROMAN_24); }
        else { col(1, 0.4, 0.4); textC(px + pw / 2, py + ph - 40, "GAME OVER", GLUT_BITMAP_TIMES_ROMAN_24); }
        col(1, 1, 1);
        int y = (int)(py + ph - 80);
        snprintf(b, sizeof b, "Level reached: %d / 5", level + 1); text(px + 40, y, b, GLUT_BITMAP_HELVETICA_18); y -= 26;
        snprintf(b, sizeof b, "Score: %d      Best: %d", score, best); text(px + 40, y, b, GLUT_BITMAP_HELVETICA_18); y -= 26;
        snprintf(b, sizeof b, "Shots: %d    Made: %d    Accuracy: %d%%", shots, made, shots ? made * 100 / shots : 0);
        text(px + 40, y, b, GLUT_BITMAP_HELVETICA_18); y -= 26;
        snprintf(b, sizeof b, "Swish: %d    Bank: %d    Rim-in: %d", nSwish, nBank, nRim);
        text(px + 40, y, b, GLUT_BITMAP_HELVETICA_18); y -= 26;
        snprintf(b, sizeof b, "Blocked by defender: %d    Best streak: %d", nBlock, bestStreak);
        text(px + 40, y, b, GLUT_BITMAP_HELVETICA_18); y -= 26;
        if (score >= best && score > 0) { col(1, 0.9, 0.3); text(px + 40, y, "NEW BEST SCORE!", GLUT_BITMAP_HELVETICA_18); }
        col(1, 1, 0.3);
        textC(px + pw / 2, py + 18, state == ST_CLEAR ? "SPACE - next level      R - restart" : "SPACE / R - play again");
        if (replaying) { col(0.9, 0.9, 0.9); text(500, 470, "Replay of last shot", GLUT_BITMAP_HELVETICA_12); }
    }
    glDisable(GL_BLEND);
}

// ======================================================================
//  GLUT CALLBACKS
// ======================================================================
static void display() {
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH);
    drawScene(); drawHUD(); drawOverlay();
    glutSwapBuffers();
}

static void reshape(int w, int h) {
    winW = w; winH = h;
    double s = std::min(w / (double)W, h / (double)H);
    int vw = (int)(W * s), vh = (int)(H * s);
    glViewport((w - vw) / 2, (h - vh) / 2, vw, vh);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); gluOrtho2D(0, W, 0, H);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
}

static void tick(int) {
    int now = glutGet(GLUT_ELAPSED_TIME);
    double dt = (now - lastMs) / 1000.0; lastMs = now;
    if (dt > 0.05) dt = 0.05;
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
            for (int s = 0; s < 240 * 6 && !f.scored && b.y > 0; s++) stepBall(b, f, DT, h);
            if (f.scored) { cnt++; if (f.rim) rm++; else if (f.board) bk++; else sw++; fa = a; fp = p; }
        }
        printf("L%d spot%d: %d scoring combos (swish %d bank %d rim %d) e.g. angle %.0f power %.0f\n", L + 1, sp + 1, cnt, sw, bk, rm, fa, fp);
    }
    return 0;
}
#else
int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutInitWindowSize(W, H);
    glutCreateWindow("Basketball Shots");
    glutIgnoreKeyRepeat(1);
    loadBest();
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
