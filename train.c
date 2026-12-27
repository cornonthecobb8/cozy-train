/* Cozy train. Rides on top of the taskbar and shows what your AI agents (or any long job) are doing.
   It never keeps code or messages: only ~\.cozy-train\events (mood + time) and WHEN sessions were last saved.
   It starts at the station (station.h, station.html), then rides once you ring the bell.
   Build: build.bat    Run: cozy-train.exe [--ride] [work|need|done|rest]    Hook: cozy-train.exe --hook need [--as codex] [--id name] [--pid N] [--json]   */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define _CRT_RAND_S
#define _WIN32_WINNT 0x0A00
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { W = 400, H = 66, TICK = 50, QUIET = 25, DONE_FOR = 180, STALE = 1800 };
enum { WORK, NEED, DONE, REST, NONE };
static const char *NAMES[] = { "work", "need", "done", "rest" };
static wchar_t here[MAX_PATH], data[MAX_PATH];     /* here = the program, data = ~\.cozy-train: settings, journal, agent moods */
static volatile LONG mood = REST;

/* ---------- what are the agents doing? ---------- */
static double unixtime(FILETIME t) { ULARGE_INTEGER u; u.LowPart = t.dwLowDateTime; u.HighPart = t.dwHighDateTime; return u.QuadPart / 1e7 - 11644473600.0; }
static double now(void) { FILETIME t; GetSystemTimeAsFileTime(&t); return unixtime(t); }
static int named(const char *s) { for (int i = 0; i < 4; i++) if (!strcmp(s, NAMES[i])) return i; return NONE; }

#include "station.h"

static int alive(DWORD pid) {
    HANDLE h = OpenProcess(SYNCHRONIZE, 0, pid); if (!h) return GetLastError() == ERROR_ACCESS_DENIED;
    int r = WaitForSingleObject(h, 0) == WAIT_TIMEOUT; CloseHandle(h); return r;
}
static int whose(const wchar_t *f) {           /* the tool's name comes first in the file name; Claude Code has only a session id */
    for (int i = 1; i < OTHER; i++) { size_t n = strlen(crew[i].id), k = 0; while (k < n && f[k] == (wchar_t)crew[i].id[k]) k++; if (k == n && f[n] == L'-') return i; }
    return !wcscmp(f, L"x.json") || (wcslen(f) == 41 && f[8] == L'-' && f[13] == L'-') ? 0 : OTHER;
}
static double tea_since; static int tea;       /* finished jobs since the last look */
static int from_events(const wchar_t *dir, double t, int *per) {
    static const int rank[] = { 2, 3, 1, 0, -1 }; double latest = tea_since; for (int i = 0; i < AGENTS; i++) per[i] = NONE;
    wchar_t p[MAX_PATH * 2]; WIN32_FIND_DATAW d; int seen = 0, need = 0, work = 0, done = 0;
    swprintf(p, MAX_PATH * 2, L"%ls\\*.json", dir);
    HANDLE f = FindFirstFileW(p, &d); if (f == INVALID_HANDLE_VALUE) return NONE;
    do {
        swprintf(p, MAX_PATH * 2, L"%ls\\%ls", dir, d.cFileName);
        HANDLE h = CreateFileW(p, GENERIC_READ, 7, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) continue;
        char b[256] = {0}, s[8] = {0}; DWORD n = 0; ReadFile(h, b, 255, &n, 0); CloseHandle(h);
        char *a = strstr(b, "\"state\": \""), *c = strstr(b, "\"time\": "); if (!a || !c) continue;
        sscanf(a + 10, "%7[a-z]", s); int m = named(s); double at = strtod(c + 8, 0), age = t - at;
        char *q = strstr(b, "\"pid\": "); DWORD pid = q ? strtoul(q + 7, 0, 10) : 0;
        if (pid && m != DONE && !alive(pid)) { DeleteFileW(p); continue; }
        if (m == NONE || (age >= STALE && !(pid && m != DONE))) continue;
        if (m == DONE && tea_since && at > tea_since) { tea++; latest = fmax(latest, at); }
        int o = whose(d.cFileName), mm = m == DONE && age >= DONE_FOR ? REST : m; if (rank[mm] > rank[per[o]]) per[o] = mm;
        seen = 1; need |= m == NEED; work |= m == WORK; done |= m == DONE && age < DONE_FOR;
    } while (FindNextFileW(f, &d));
    FindClose(f); tea_since = latest;
    return !seen ? NONE : need ? NEED : work ? WORK : done ? DONE : REST;
}
static int from_age(double a) { return a < QUIET ? WORK : a < QUIET + DONE_FOR ? DONE : REST; }

static wchar_t recent[64][MAX_PATH]; static int nrecent;
static void look(const wchar_t *dir, int deep, double t) {     /* .jsonl files saved in the last hour, a few folders down */
    wchar_t p[MAX_PATH * 2]; WIN32_FIND_DATAW d; swprintf(p, MAX_PATH * 2, L"%ls\\*", dir);
    HANDLE f = FindFirstFileExW(p, FindExInfoBasic, &d, FindExSearchNameMatch, 0, FIND_FIRST_EX_LARGE_FETCH); if (f == INVALID_HANDLE_VALUE) return;
    do {
        if (d.cFileName[0] == L'.') continue;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (deep) { swprintf(p, MAX_PATH * 2, L"%ls\\%ls", dir, d.cFileName); look(p, deep - 1, t); } continue; }
        size_t n = wcslen(d.cFileName);
        if (n > 6 && !wcscmp(d.cFileName + n - 6, L".jsonl") && t - unixtime(d.ftLastWriteTime) < 3600 && nrecent < 64 &&
            swprintf(recent[nrecent], MAX_PATH, L"%ls\\%ls", dir, d.cFileName) > 0) nrecent++;
    } while (FindNextFileW(f, &d));
    FindClose(f);
}
static void scan(double t) {
    wchar_t home[MAX_PATH], p[MAX_PATH * 2]; nrecent = 0; if (!GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH)) return;
    swprintf(p, MAX_PATH * 2, L"%ls\\.claude\\projects", home); look(p, 1, t);
    swprintf(p, MAX_PATH * 2, L"%ls\\.codex\\sessions", home); look(p, 3, t);       /* year\month\day */
}
static double newest(int codex) {
    double m = 0; WIN32_FILE_ATTRIBUTE_DATA d;
    for (int i = 0; i < nrecent; i++) if (!wcsstr(recent[i], L"\\.codex\\") == !codex && GetFileAttributesExW(recent[i], GetFileExInfoStandard, &d)) m = fmax(m, unixtime(d.ftLastWriteTime));
    return m;
}
static DWORD WINAPI watch(void *x) {
    (void)x; wchar_t ev[MAX_PATH + 16]; double scanned = 0; int per[AGENTS], n = 0; tea_since = now(); swprintf(ev, MAX_PATH + 16, L"%ls\\events", data);
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
    for (;; Sleep(2000)) {
        double t = now(); int m = from_events(ev, t, per);
        if (m == NONE) {                        /* nothing linked yet: guess from when sessions were last saved */
            if (fabs(t - scanned) > 30) { scan(t); scanned = t; }
            double a = newest(0), b = newest(1); m = from_age(t - fmax(a, b)); if (t - a < 3600) per[0] = from_age(t - a);
            if (t - b < 3600) per[1] = from_age(t - b);
        }
        for (int i = 0; i < AGENTS; i++) { int was = crew[i].mood; if (per[i] < DONE && was >= DONE) crew[i].since = t; InterlockedExchange(&crew[i].mood, per[i]); }   /* since = when this job began */
        note(m == WORK, tea); tea = 0; if (++n % 15 == 0) save_journal();
        InterlockedExchange(&mood, m);
    }
    return 0;
}

/* ---------- drawing ---------- */
static uint32_t buf[W * H], rooms[2][29][86];
static int F; static double sp, off, ang;
#define X(rgb) (0xFF000000u | (rgb))
static int rnd(double v) { return (int)floor(v + .5); }
static void r(uint32_t c, double fx, double fy, int w, int h) {
    int x = rnd(fx), y = rnd(fy), x0 = x < 0 ? 0 : x, x1 = x + w > W ? W : x + w, y1 = y + h > H ? H : y + h;
    for (int j = y < 0 ? 0 : y; j < y1; j++) for (int i = x0; i < x1; i++) buf[j * W + i] = X(c);
}
static uint32_t pal(char c) {
    switch (c) {
    case 'k': return 0x2a1c22; case 'w': return 0xfff1d6; case 'g': return 0x58a868; case 'G': return 0x3c7d52; case 'p': return 0xf2a48c;
    case 'b': return 0x95603c; case 'B': return 0x744729; case 't': return 0xdeb58a; case 'm': return 0xdfa93f; case 'M': return 0xb67f2d;
    case 'h': return 0x5a3829; case 's': return 0xf3c49b; case 'c': return 0x5b80b5; case 'C': return 0x436293; case 'y': return 0xffe27a;
    case 'e': return 0xffffff; case 'o': return 0x8f8797; case 'O': return 0x6b6475; case 'u': return 0x7da6d6; case 'U': return 0x5b80b5; }
    return 0;
}
static const char
*BEAR = ".bb.....bb.|.bBbbbbbBb.|.bbbbbbbbb.|.bbbbbbbbb.|.bkkbbbkkb.|.bbbtttbbb.|.bbttkttbb.|..bbtttbb..|.mmmmmmmmm.|mmmMmmmMmmm|mmmMmmmMmmm|mmmmmmmmmmm|mMmmmmmmmMm|.bbb...bbb.",
*HUMAN = "..hhhhh..|.hhhhhhh.|.hhsssshh|.hsssssh.|.sekseks.|.sssssss.|..sskss..|...sss...|.ccccccc.|.cCcccCc.|.cCcccCc.|.cCcccCc.|.ccccccc.|..kk.kk..",
*CAT = "o...o.....|ooooo..oo.|okoko.o..o|ooooooooo.|.oOoooOoo.";
static void spr(const char *a, int x, int y) { for (int i = 0; *a; a++) { if (*a == '|') { i = 0; y++; continue; } if (*a != '.') r(pal(*a), x + i, y, 1, 1); i++; } }
static void make_rooms(void) {
    for (int b = 0; b < 2; b++) for (int j = 0; j < 29; j++) for (int i = 0; i < 86; i++) {
        double d = hypot((i - 43 + .5) * .62, j - 4) + ((i + j) & 1) * 3 - b * 9;
        rooms[b][j][i] = X(d > 27 ? 0xb9703f : d > 19 ? 0xd58d48 : d < 10 ? 0xffd07c : 0xe9a552);
    }
}
static uint32_t shade(uint32_t c, double k) { int o[3]; for (int i = 0; i < 3; i++) { int v = rnd((c >> i * 8 & 255) * k); o[i] = v > 255 ? 255 : v; } return o[2] << 16 | o[1] << 8 | o[0]; }
static void car(int x, int w, int y, int bright) {
    uint32_t c = look_.car;
    r(shade(c, .55), x-3, y, w+6, 2); r(shade(c, .82), x-2, y+2, w+4, 3); r(c, x, y+5, w, 37); r(shade(c, 1.2), x, y+5, w, 1);
    r(shade(c, .72), x, y+38, w, 4); r(0xe2a552, x+3, y+39, w-6, 1);
    int ix = x+4, iy = y+8, iw = w-8, ih = 29, lx = x + w/2;
    for (int j = 0; j < ih; j++) memcpy(&buf[(iy+j)*W + ix], rooms[bright][j], iw * 4);
    r(0x7a4632, ix, iy+ih-4, iw, 4); for (int i = 6; i < iw; i += 12) r(0x5f3528, ix+i, iy+ih-4, 1, 4); r(0x935840, ix, iy+ih-4, iw, 1);
    r(0x4a2c2c, lx, iy, 1, 3); r(0xd9654f, lx-3, iy+3, 7, 2); r(0xee8462, lx-2, iy+2, 5, 1); r(0xfff3bf, lx-1, iy+5, 3, 2);
}
/* one of the crew, the same drawing as in station.html. st is what they are doing; at the desk they get the good chair. */
static void rider(int x, int y, const Agent *a, int st, int seat) {
    static const uint32_t body[] = { 0xfff1d6, 0xb7b1c6, 0xe98d4c, 0xb08f6b }; const uint32_t K_ = 0x2a1c22, w = 0xfff1d6, B = body[a->kind], d = shade(B, .82); int k = a->kind, f = F + seat * 37;
    if (st == WORK && seat) y -= (f / 10) % 2;
    if (k == 2) { r(B, x-2, y+9, 3, 3); r(w, x-2, y+8, 2, 1); }
    r(B, x+3, y+2, 5, 1); r(B, x+2, y+3, 7, 1); r(B, x+1, y+4, 9, 4); r(B, x+2, y+8, 7, 5); r(d, x+3, y+13, 2, 1); r(d, x+6, y+13, 2, 1);
    if (k == 1 || k == 2) { r(B, x+1, y+1, 2, 3); r(B, x+8, y+1, 2, 3); r(d, x+1, y, 1, 1); r(d, x+9, y, 1, 1); }
    if (k == 1) { r(d, x+4, y+2, 1, 2); r(d, x+6, y+2, 1, 2); }
    if (k == 0 && !a->hat) { r(0x5a9a55, x+5, y+1, 1, 1); r(0x7cc070, x+5, y, 1, 1); r(0x7cc070, x+6, y-1, 2, 1); }
    if (k == 2) { r(w, x+1, y+6, 2, 2); r(w, x+8, y+6, 2, 2); r(w, x+3, y+7, 5, 1); }
    if (k == 3) { r(0xfff6e0, x+2, y+4, 3, 3); r(0xfff6e0, x+6, y+4, 3, 3); r(0xe9a03f, x+5, y+6, 1, 2); } else r(K_, x+5, y+7, 1, 1);
    if (st == REST) { r(K_, x+2, y+6, 2, 1); r(K_, x+7, y+6, 2, 1); }
    else if (f % 110 <= 106) { r(K_, x+3, y+5, 1, 1); r(K_, x+7, y+5, 1, 1); }
    if (k != 3 && st != REST) { r(0xf2a48c, x+2, y+6, 1, 1); r(0xf2a48c, x+8, y+6, 1, 1); }
    r(a->scarf, x+2, y+8, 7, 2); r(shade(a->scarf, .75), x+7, y+10, 2, 3);
    if (a->hat == 1) { r(0x33456e, x+2, y, 7, 2); r(0xe9c04a, x+5, y+1, 1, 1); r(0x22304f, x+1, y+2, 9, 1); }
    if (a->hat == 2) { r(0xd9654f, x+2, y, 7, 2); r(w, x+1, y+2, 9, 1); r(w, x+5, y-1, 1, 1); }
    if (a->hat == 3) { r(0xf29ab0, x+7, y+1, 3, 1); r(0xf29ab0, x+8, y, 1, 3); r(0xffe27a, x+8, y+1, 1, 1); }
    if (a->hat == 4) { r(0x3a3140, x+2, y+1, 7, 1); r(0x3a3140, x, y+4, 2, 3); r(0x3a3140, x+9, y+4, 2, 3); r(0xd9654f, x, y+5, 1, 1); r(0xd9654f, x+10, y+5, 1, 1); }
    if (st == WORK) { if (seat) { r(0xfffaf0, x+9, y+8, 4, 5); r(0xa79aa6, x+10, y+9, 2, 1); r(0xa79aa6, x+10, y+11, 1 + (f/12) % 2, 1); r(B, x+8, y+10, 2, 1); } else r(B, x+9, y+8, 5 + (f/5) % 3, 2); }
    if (st == NEED) { r(B, x+9, y+4, 2, 5); r(B, x+10, y+1, 2, 4); r(0x5a3829, x+11, y-2, 5, 1); r(0xfff7c2, x+11, y-1, 5, 5); r(0xffc84f, x+12, y, 3, 3); r(0x5a3829, x+11, y+4, 5, 1); }
    if (st == DONE) { int cx = seat ? x+9 : x+14; r(B, x+8, y+9, seat ? 2 : 6, 1); r(0x7da6d6, cx, y+7, 4, 4); r(0x7da6d6, cx+4, y+8, 1, 2); r(w, cx+2, y+4-(f>>3)%2, 1, 2); }
    if (st == REST) { r(shade(a->scarf, .85), x+1, y+10, 9, 4); r(a->scarf, x+1, y+10, 9, 1); double v = fmod(f*.08, 8), zx = x+9+v*.4, zy = y+3-v; r(w, zx, zy, 3, 1); r(w, zx+1, zy+1, 1, 1); r(w, zx, zy+2, 3, 1); }
}
static void window(int x, int y) {
    r(0x6f3f33, x-1, y-1, 18, 13); r(0x2c3a63, x, y, 16, 11); r(0x3b4c7c, x, y+7, 16, 4);
    for (int i = 0; i < 4; i++) { double v = fmod(F * .8 + i * 5, 10); r(0x9db4e6, x + (i*5 + (int)(v / 3)) % 16, y + v, 1, v < 9 ? 2 : 1); }
    r(0x6f3f33, x+8, y, 1, 11); r(0xd9654f, x-1, y-1, 3, 8); r(0xd9654f, x+14, y-1, 3, 8);
}
static void wheel(int x, int n) {
    for (int j = -n; j <= n; j++) for (int i = -n; i <= n; i++) { int d = i*i + j*j; if (d <= n*n + 1) r(d > (n-1)*(n-1) ? 0xa79aa6 : 0x3a3140, x+i, H-1-n+j, 1, 1); }
    for (int k = 0; k < 4; k++) { double a = ang / n + k * 1.5707963267948966; r(0xd8c8c4, x + cos(a)*(n-2), H-1-n + sin(a)*(n-2), 1, 1); }
    r(0xd8c8c4, x, H-1-n, 1, 1);
}
static int K, TK, PX, PY, VW = W, VX;
#include "talk.h"
static uint32_t snap[W * H];
static void outline(int id, int x, int y, int w, int h) {      /* a soft edge around whoever the mouse rests on */
    if (hover != id) return;
    static unsigned char on[W * H]; for (int i = 0; i < W * H; i++) on[i] = snap[i] != buf[i];
    for (int j = y - 4; j < y + h + 1; j++) for (int i = x - 4; i < x + w + 6; i++) if (i > 0 && j > 0 && i < W - 1 && j < H - 1 && !on[j*W+i] && (on[j*W+i-1] || on[j*W+i+1] || on[(j-1)*W+i] || on[(j+1)*W+i])) buf[j*W+i] = X(0xfffbe8);
}
static void who_spr(int id, const char *a, int x, int y, int w, int h) { if (hover == id) memcpy(snap, buf, sizeof buf); spr(a, x, y); outline(id, x, y, w, h); hotspot(id, x, y, w, h); }
static void step(int st) { F++; sp += ((st == WORK) - sp) * .06; off += sp * 1.2; ang += sp * 1.2; }
static void draw(int st) {
    int f = F, g = H - 1, a = 74, b = 178, need = st == NEED && sp < .3; const uint32_t w = 0xfff1d6;
    int on[AGENTS], n = 0; for (int i = 0; i < AGENTS; i++) if (crew[i].linked || crew[i].mood != NONE) on[n++] = i;
    memset(buf, 0, sizeof buf); nhot = 0;
    for (int i = 0; i < 4; i++) {
        double x = fmod(i * 128 - off, 512); if (x < 0) x += 512; x -= 40;
        if (i % 2) { r(0x3d5a4c, x, g-6, 14, 7); r(0x4f7560, x+3, g-9, 8, 4); r(0x6b9a72, x+5, g-8, 2, 1); }
        else { r(0x51475c, x, g-27, 2, 28); r(0x51475c, x-2, g-29, 6, 2); r(0xffe08a, x-1, g-27, 4, 4); }
    }
    int y = g - 49 + (sp > .4 && (f >> 3) % 2);
    if (need) {
        r(0x8c6a50, a-66, g-4, 58, 5); r(0xa98264, a-66, g-4, 58, 1); r(0x6b4d3a, a-40, g-23, 2, 19); r(0xf0d6a0, a-51, g-31, 24, 10);
        r(0x6b4d3a, a-43, g-27, 8, 2); r(0x6b4d3a, a-38, g-29, 2, 6); r(0x6b4d3a, a-36, g-28, 1, 4);
    }
    r(0x4b3f4c, a+92, y+36, 14, 2); r(0x4b3f4c, b+92, y+36, 14, 2);
    car(a, 94, y, 0); window(a+38, y+13);
    r(0x6d3f5b, a+7, y+19, 3, 14); r(0x83506e, a+9, y+27, 30, 6); who_spr(BEAR_, BEAR, a+10, y+17 + (f/22) % 2, 11, 14); r(0x6d3f5b, a+9, y+32, 30, 2); if (n < 6) who_spr(HUMAN_, HUMAN, a+20, y+18, 9, 14);
    if (!bear.told && who != BEAR_) { int d = y+9 + (f/16) % 2; r(0xfff6e0, a+9, d, 13, 5); r(0xfff6e0, a+10, d-1, 11, 7); r(0xfff6e0, a+14, d+6, 3, 1); r(0x6b4433, a+12, d+2, 1, 1); r(0x6b4433, a+15, d+2, 1, 1); r(0x6b4433, a+18, d+2, 1, 1); }
    r(0x7a4a33, a+58, y+17, 28, 1);
    static const uint32_t books[] = { 0x58a868, 0xd9654f, 0x5b80b5, 0xe9c46a, 0x83506e, 0x58a868, 0xd9654f };
    for (int i = 0; i < 7; i++) r(books[i], a+60+i*3, y+12+(i%3==1), 2, 5-(i%3==1));
    if (bear.trip > 3 || (bear.trip == 3 && bear.told)) { r(0xf7c9b8, a+82, y+14, 4, 3); r(0xfff1e6, a+83, y+13, 2, 3); r(0xe59a8c, a+84, y+15, 1, 2); }     /* the shell */
    if (n < 4) { who_spr(CAT_, CAT, a+68, y+28, 10, 5); r(0xd9654f, a+62, y+33, 22, 1); }
    car(b, 94, y, need); window(b+12, y+13); window(b+56, y+13);
    r(0x3f3843, b+76, y+21, 12, 12); r(0x57505c, b+76, y+21, 12, 1); r((f>>2)%2 ? 0xff9a4a : 0xffb765, b+79, y+26, 6, 4);
    r(0xc2d3d6, b+79, y+16, 7, 5); r(0xc2d3d6, b+86, y+17, 2, 1); r(0x3f3843, b+81, y+15, 3, 1);
    for (int i = 0; i < 2; i++) { double v = fmod(f*.15 + i*3, 5); r(w, b+82+(int)v%2, y+14-v, 1, 1); }
    r(0x6b3f2c, b+46, y+25, 19, 2); r(0x6b3f2c, b+48, y+27, 2, 6); r(0x6b3f2c, b+61, y+27, 2, 6);
    const int seats[AGENTS] = { b+33, b+14, a+43, a+58, a+74, a+20 };
    int up = n ? crew[on[0]].mood : NONE; if (up == NONE) up = REST;
    if (n && up != REST) r(0xfffaf0, b+51, y+24, 9, 1);
    if (up == WORK) { int v = (f/5)%3; r(0xfffaf0, b+61, y+23, 4, 2); r(0x46578c, b+48+v, y+20, 1, 4); }
    if (up == DONE) { r(0xf0c24b, b+57, y+21, 5, 3); r(0xf0c24b, b+58, y+20, 3, 1); r(0xa87722, b+56, y+24, 7, 1); }
    for (int i = n; i--;) { int m = crew[on[i]].mood, id = on[i]; if (hover == id) memcpy(snap, buf, sizeof buf); rider(seats[i], y+19, &crew[id], m == NONE ? REST : m, i); outline(id, seats[i], y+19, 11, 14); hotspot(id, seats[i], y+19, 11, 14); }
    if (look_.lights) { static const uint32_t bulb[] = { 0xffe27a, 0xf28a6a, 0x8fd0a0, 0x9dc3f0 }; for (int c = 0; c < 2; c++) for (int i = 0; i < 12; i++) r(bulb[(i + (f>>4)) % 4], (c ? b : a)+3+i*8, y+6+i%2, 2, 2); }
    if (look_.cat) spr(CAT, a+60, y-5);
    if (look_.flag) { r(0x6b4433, b+4, y-14, 1, 14); r(0xe9c04a, b+5, y-14+(f>>4)%2, 9, 5); }
    if (need) {
        int x = b+47;
        r(0x4a2c2c, x-1, y-3, 3, 3); r(0x4a2c2c, x-4, y-4, 9, 1); r(0xffe27a, x-3, y-11, 7, 7); r(0xfff9d6, x-1, y-9, 3, 4); r(0x4a2c2c, x-4, y-12, 9, 1);
        if ((f/14) % 2) { static const int d[] = { -9, -8, 8, 9 }; for (int i = 0; i < 4; i++) r(0xffd36b, x+d[i], y-8, 1, 1);
            for (int s = -7; s <= 7; s += 14) { r(0xffd36b, x+s, y-13, 1, 1); r(0xffd36b, x+s, y-3, 1, 1); } }
    }
    int e = b+106; const uint32_t E = look_.eng, E5 = shade(E, .55), E6 = shade(E, .6);
    r(shade(E, .75), e, y+8, 24, 34); r(E5, e-2, y+5, 28, 3); r(0x6f3f33, e+4, y+12, 14, 11); r(0xffd07c, e+5, y+13, 12, 9);
    r(E, e+24, y+22, 30, 20); r(shade(E, 1.35), e+24, y+22, 30, 2); r(0xe2a552, e+34, y+22, 2, 20); r(0xe2a552, e+46, y+22, 2, 20);
    r(E6, e+42, y+10, 7, 12); r(shade(E, .45), e+40, y+8, 11, 3); r(0xffe9a0, e+54, y+26, 3, 6); r(E6, e+52, y+38, 8, 4); r(0xe2a552, e+27, y+18, 5, 4);
    if (sp > .15) for (int i = 0; i < 4; i++) { double v = fmod(f*.5 + i*9, 36); int n = 3 - (int)(v/14); r(v < 18 ? 0xc3c7d6 : 0x9297ab, e+44 - v*(.3+sp*.8), y+5 - v*.4, n, n); }
    static const int wx[] = { 16, 30, 64, 78 }; for (int i = 0; i < 4; i++) { wheel(a+wx[i], 5); wheel(b+wx[i], 5); }
    wheel(e+10, 7); wheel(e+32, 5); wheel(e+47, 5);
}

/* ---------- window ---------- */
static HDC mem; static uint32_t *big; static int slide, forced = NONE, always, hidden, paused; static double alpha = 1; static UINT period;
static void place(void) {
    RECT a; SystemParametersInfoW(SPI_GETWORKAREA, 0, &a, 0); int base = (GetSystemMetrics(SM_CYSCREEN) + 270) / 540; if (base < 1) base = 1;
    static const int half[] = { 1, 2, 3, 4 }; int k = (base * half[look_.size] + 1) / 2, fit = (a.right - a.left) / W; if (k > fit) k = fit;       /* whole numbers only, so the pixels stay square */
    if (k < 1) k = 1;
    TK = k > base ? k : base;                    /* words never get smaller than normal */
    if (k != K) {
        hush();
        K = k; BITMAPINFO bi = { .bmiHeader = { sizeof(BITMAPINFOHEADER), W*K, -H*K, 1, 32, BI_RGB } };
        HBITMAP b = CreateDIBSection(0, &bi, 0, (void **)&big, 0, 0); if (!b) ExitProcess(1); DeleteObject(SelectObject(mem, b));
    }
    VX = look_.place == 0 ? 4 : 0; VW = look_.place == 2 ? W - 48 : W - VX;       /* trim the empty track so the train sits right in the corner */
    PX = look_.place == 0 ? a.left : look_.place == 2 ? a.right - VW*K : a.left + (a.right - a.left - VW*K) / 2; PY = a.bottom - H*K;
    int room = PX - a.left; if (slide > room) slide = room;
}
static void show(void) {
    for (int j = 0; j < H; j++) {
        uint32_t *o = big + (size_t)j * K * W * K, *p = o;
        for (int i = 0; i < W; i++) for (int n = 0; n < K; n++) *p++ = buf[j*W + i];
        for (int n = 1; n < K; n++) memcpy(o + n * W * K, o, W * K * 4);
    }
    POINT at = { PX - slide, PY }, zero = { VX*K, 0 }; SIZE s = { VW*K, H*K }; BLENDFUNCTION bl = { AC_SRC_OVER, 0, (BYTE)(alpha * 255), AC_SRC_ALPHA };
    UpdateLayeredWindow(win, 0, &at, &s, mem, &zero, 0, &bl, ULW_ALPHA);
}
static int fullscreen(HWND h) {
    wchar_t n[32]; RECT b; if (!GetClassNameW(h, n, 32) || !GetWindowRect(h, &b)) return 0;
    return wcscmp(n, L"Progman") && wcscmp(n, L"WorkerW") && b.left <= 0 && b.top <= 0 && b.right >= GetSystemMetrics(SM_CXSCREEN) && b.bottom >= GetSystemMetrics(SM_CYSCREEN);
}
static void rate(UINT ms) { if (ms != period) { period = ms; SetCoalescableTimer(win, 1, ms, 0, ms > 100 ? 50 : 10); } }
static void tray(DWORD what) {                 /* small engine next to the clock: click for the station */
    static HICON ic; NOTIFYICONDATAW d = { .cbSize = sizeof d, .hWnd = win, .uID = 1, .uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP, .uCallbackMessage = WM_APP + 2 };
    if (!ic) {
        static const char *art = "................|..OOO.......w...|...O......ww....|..kkkkkkk..kkk..|...ggggg....k...|...gyyyg....k...|...gyyyg....k...|...gyyyggggggg..|...ggggggGggGgg.|...ggggggGggGgy.|...ggggggGggGgg.|..kkkkkkkkkkkkkk|..oOo.oOo..oOo..|..OkO.OkO..OkO..|..oOo.oOo..oOo..|................";
        BITMAPINFO bi = { .bmiHeader = { sizeof(BITMAPINFOHEADER), 32, -32, 1, 32, BI_RGB } }; uint32_t *p; HBITMAP c = CreateDIBSection(0, &bi, 0, (void **)&p, 0, 0), m = CreateBitmap(32, 32, 1, 1, 0); if (!c || !m) return;
        int x = 0, y = 0; for (const char *s = art; *s; s++) { if (*s == '|') { x = 0; y++; continue; } uint32_t v = *s == '.' ? 0 : X(pal(*s)); for (int i = 0; i < 4; i++) p[(y*2 + i/2)*32 + x*2 + i%2] = v; x++; }
        ICONINFO ii = { TRUE, 0, 0, m, c }; ic = CreateIconIndirect(&ii); DeleteObject(c); DeleteObject(m);
    }
    d.hIcon = ic; wcscpy(d.szTip, L"Cozy train: click for the station"); Shell_NotifyIconW(what, &d);
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    static ULONGLONG checked; static UINT taskbar; if (!taskbar) taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_SETCURSOR) { SetCursor(LoadCursorW(0, (LPCWSTR)IDC_HAND)); return 1; }
    if (m == WM_LBUTTONDOWN) { int id = hit((double)(short)LOWORD(lp) / K + VX, (double)(short)HIWORD(lp) / K); if (id >= 0) talk(id); else hush(); return 0; }
    if (m == WM_DESTROY || (m == WM_ENDSESSION && wp)) { save_journal(); if (m == WM_ENDSESSION) return 0; tray(NIM_DELETE); close_station(); PostQuitMessage(0); return 0; }
    if (m == taskbar) { tray(NIM_ADD); return 0; }
    if (m == WM_APP || (m == WM_APP + 2 && lp == WM_LBUTTONUP)) { open_station(); checked = 0; rate(TICK); return 0; }
    if (m == WM_APP + 1) { next_trip(1); slide = 520 * K; alpha = 0; sp = 1; checked = 0; rate(TICK); return 0; }       /* the bell rang: roll in from the side */
    if (m == WM_APP + 2 && lp == WM_RBUTTONUP) {
        HMENU u = CreatePopupMenu(); AppendMenuW(u, 0, 1, L"Go to the station"); HMENU z = CreatePopupMenu(); static const wchar_t *names[] = { L"Small", L"Medium", L"Large", L"Huge" };
        for (int i = 0; i < 4; i++) AppendMenuW(z, i == look_.size ? MF_CHECKED : 0, 10 + i, names[i]);
        AppendMenuW(u, MF_POPUP, (UINT_PTR)z, L"Size"); AppendMenuW(u, 0, 2, L"Put the train away"); POINT c; GetCursorPos(&c); SetForegroundWindow(h);
        int k = TrackPopupMenu(u, TPM_RETURNCMD | TPM_RIGHTBUTTON, c.x, c.y, 0, h, 0); DestroyMenu(u); if (k == 1) PostMessageW(h, WM_APP, 0, 0); if (k == 2) DestroyWindow(h);
        if (k >= 10) { EnterCriticalSection(&desk); look_.size = k - 10; save_settings(); LeaveCriticalSection(&desk); checked = 0; }
        return 0;
    }
    if (m != WM_TIMER) return DefWindowProcW(h, m, wp, lp);
    ULONGLONG t = GetTickCount64();
    if (t - checked >= 1000) {                    /* once a second: housekeeping */
        checked = t; wchar_t s[MAX_PATH + 8]; swprintf(s, MAX_PATH + 8, L"%ls\\stop", here);
        if (GetFileAttributesW(s) != INVALID_FILE_ATTRIBUTES) { DeleteFileW(s); DestroyWindow(h); return 0; }
        HWND fg = GetForegroundWindow(); int hide = at_station || (fg && fullscreen(fg)); paused = at_station || (!always && (hide || !fg));   /* no foreground = locked */
        if (hide != hidden) { hidden = hide; ShowWindow(h, hide ? SW_HIDE : SW_SHOWNOACTIVATE); }
        if (!hide) { place(); SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); next_trip(0); } else hush();
    }
    if (paused) { rate(1000); return 0; }
    POINT c = { -1, -1 }; GetCursorPos(&c);
    int over = !slide && c.x > PX && c.x < PX + VW*K && c.y > PY - 10 && c.y < PY + H*K, busy = over || who >= 0; double goal = mouse(c, over) || !over ? 1 : .25; int fading = fabs(goal - alpha) > .02;
    if (fading) alpha += (goal - alpha) * .3;
    int st = forced != NONE ? forced : (int)mood; if (slide) { slide -= slide / 22 + 1; if (slide > 60) st = WORK; if (slide < 0) slide = 0; }
    for (UINT n = period >= 1000 ? 1 : period / TICK; n--;) step(st);
    draw(st); show(); rate(sp > .02 || fading || slide || busy ? TICK : 200);   /* 20 pictures a second when moving, 5 when still */
    return 0;
}

/* ---------- hook: saves only the mood and the time ---------- */
static void clean(char *o, const char *p) {      /* keep only letters, digits and dashes */
    int i = 0; for (; *p && *p != '"' && i < 64; p++) if ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '-') o[i++] = *p;
    if (i) o[i] = 0;
}
static void heard(const char *id) {             /* lets the station stamp the ticket */
    wchar_t p[MAX_PATH + 32]; DWORD n; swprintf(p, MAX_PATH + 32, L"%ls\\events\\%hs.seen", data, id);
    HANDLE h = CreateFileW(p, GENERIC_WRITE, 7, 0, CREATE_ALWAYS, 0, 0); if (h != INVALID_HANDLE_VALUE) { WriteFile(h, "1", 1, &n, 0); CloseHandle(h); }
}
static void refresh_helper(void) {            /* agents call a copy in the data folder, so this folder can be moved or deleted. Keep it up to date. */
    wchar_t a[MAX_PATH + 32], b[MAX_PATH + 32]; WIN32_FILE_ATTRIBUTE_DATA x, y; GetModuleFileNameW(0, a, MAX_PATH); swprintf(b, MAX_PATH + 32, L"%ls\\cozy-train.exe", data);
    if (!GetFileAttributesExW(b, GetFileExInfoStandard, &y) || !GetFileAttributesExW(a, GetFileExInfoStandard, &x)) return;
    if (x.nFileSizeLow == y.nFileSizeLow && !CompareFileTime(&x.ftLastWriteTime, &y.ftLastWriteTime)) return;
    for (int i = 0; i < 5 && !CopyFileW(a, b, 0); i++) Sleep(50);
}
static void hook(int argc, char **argv) {
    static char b[65536]; DWORD n, len = 0; HANDLE in = GetStdHandle(STD_INPUT_HANDLE); char id[65] = "x", as[65] = "", junk[4096], *state = argv[2]; int own = 0; unsigned long pid = 0;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--json")) { WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "{}", 2, &n, 0); continue; }
        if (i + 1 >= argc) break;
        if (!strcmp(argv[i], "--as")) clean(as, argv[++i]);
        else if (!strcmp(argv[i], "--id")) { clean(id, argv[++i]); own = 1; }
        else if (!strcmp(argv[i], "--pid")) pid = strtoul(argv[++i], 0, 10);
    }
    if (!own) {
        while (len < sizeof b - 1 && ReadFile(in, b + len, sizeof b - 1 - len, &n, 0) && n) len += n;
        while (len == sizeof b - 1 && ReadFile(in, junk, sizeof junk, &n, 0) && n) {}
        static const char *keys[] = { "\"conversation_id\"", "\"session_id\"", "\"sessionId\"" };
        for (int i = 0; i < 3; i++) { char *p = strstr(b, keys[i]); if (p && (p = strchr(p + strlen(keys[i]), ':')) && (p = strchr(p, '"'))) { clean(id, p + 1); break; } }
    }
    wchar_t f[MAX_PATH + 160], tmp[MAX_PATH + 176]; swprintf(f, MAX_PATH + 160, L"%ls\\events", data); CreateDirectoryW(f, 0);
    if (!*as) heard("claude"); else for (int i = 1; i < AGENTS; i++) if (!strcmp(as, i == OTHER ? "job" : crew[i].id)) heard(crew[i].id);
    swprintf(f, MAX_PATH + 160, L"%ls\\events\\%hs%ls%hs.json", data, as, *as ? L"-" : L"", id);
    if (!strcmp(state, "end")) { DeleteFileW(f); return; }
    if (named(state) == NONE) return;
    swprintf(tmp, MAX_PATH + 176, L"%ls.%lu", f, GetCurrentProcessId());
    HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); if (h == INVALID_HANDLE_VALUE) return;
    n = sprintf(b, "{\"state\": \"%s\", \"time\": %.3f", state, now()); if (pid) n += sprintf(b + n, ", \"pid\": %lu", pid); b[n++] = '}';
    WriteFile(h, b, n, &n, 0); CloseHandle(h);
    if (!MoveFileExW(tmp, f, MOVEFILE_REPLACE_EXISTING)) DeleteFileW(tmp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int sw) {
    (void)prev; (void)cmd; (void)sw; GetModuleFileNameW(0, here, MAX_PATH); *wcsrchr(here, L'\\') = 0;
    wchar_t h[MAX_PATH]; if (!GetEnvironmentVariableW(L"USERPROFILE", h, MAX_PATH - 80)) return 1;
    swprintf(data, MAX_PATH, L"%ls\\.cozy-train", h); CreateDirectoryW(data, 0);
    int n = __argc; char **v = __argv;
    if (n > 2 && !strcmp(v[1], "--hook")) { hook(n, v); return 0; }
    make_rooms(); load(); load_bear();
    if (n > 3 && !strcmp(v[1], "--dump")) {       /* test: save picture number N of a mood */
        int st = named(v[2]), who = n > 4 ? atoi(v[4]) : 1; for (int i = 0; i < AGENTS; i++) { crew[i].linked = 0; crew[i].mood = who >> i & 1 ? (n > 5 ? (st + i) % 4 : st) : NONE; }
        if (n > 6) hover = atoi(v[6]);
        for (int i = atoi(v[3]); i--;) step(st);
        draw(st);
        draw(st);
        DWORD o; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), buf, sizeof buf, &o, 0); return 0; }
    if (n > 2 && !strcmp(v[1], "--check")) {      /* test: what mood does this folder mean? */
        wchar_t d[MAX_PATH]; MultiByteToWideChar(CP_ACP, 0, v[2], -1, d, MAX_PATH); int per[AGENTS], m = from_events(d, now(), per); if (m == NONE) { scan(now()); m = 10 + from_age(now() - fmax(newest(0), newest(1))); }
        char o[64]; DWORD k = 0; for (int i = 0; i < AGENTS; i++) k += sprintf(o + k, "%s:%s ", crew[i].id, per[i] == NONE ? "-" : NAMES[per[i]]); WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), o, k, &k, 0); return m; }
    int ride = 0; for (int i = 1; i < n; i++) { if (!strcmp(v[i], "--ride")) ride = 1; if (!strcmp(v[i], "--no-browser")) no_browser = 1; if (named(v[i]) != NONE) forced = named(v[i]); if (!strcmp(v[i], "--always")) always = 1; }
    wchar_t me[MAX_PATH]; wcscpy(me, here); for (wchar_t *c = me; *c; c++) if (*c == L'\\') *c = L'/';
    CreateMutexW(0, 0, me); if (GetLastError() == ERROR_ALREADY_EXISTS) {      /* already riding: go back to the station */
        HWND o = FindWindowW(L"CozyTrain", me); if (o) { AllowSetForegroundWindow(ASFW_ANY); PostMessageW(o, WM_APP, 0, 0); } return 0; }
    InitializeCriticalSection(&desk); refresh_helper();
    wchar_t s[MAX_PATH + 8]; swprintf(s, MAX_PATH + 8, L"%ls\\stop", here); DeleteFileW(s);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW c = { .lpfnWndProc = proc, .hInstance = inst, .lpszClassName = L"CozyTrain" }; RegisterClassW(&c);
    win = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"CozyTrain", me, WS_POPUP, 0, 0, 1, 1, 0, 0, inst, 0);
    if (!win) return 1;
    mem = CreateCompatibleDC(0); place(); make_bubble(inst); if (ride) { draw(REST); show(); ShowWindow(win, SW_SHOWNOACTIVATE); } else { hidden = 1; open_station(); }
    tray(NIM_ADD);
    CloseHandle(CreateThread(0, 0, watch, 0, 0, 0)); rate(TICK);
    MSG m; while (GetMessageW(&m, 0, 0, 0) > 0) DispatchMessageW(&m);
    return 0;
}
