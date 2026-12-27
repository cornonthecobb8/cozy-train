/* The station: settings, the journal, and a tiny private web page that only this PC can open.
   It runs only while the station window is open. */
enum { AGENTS = 6, OTHER = 5 };
typedef struct { const char *id, *tool; const wchar_t *folder, *file; char name[64]; int kind, hat; uint32_t scarf; int linked; volatile LONG mood; double since; } Agent;
static Agent crew[AGENTS] = {
    { "claude", "Claude Code", L".claude", L".claude\\settings.json", "Pip", 0, 0, 0x58a868, 0, NONE, 0 },
    { "codex", "Codex", L".codex", L".codex\\hooks.json", "Juniper", 1, 4, 0x5b80b5, 0, NONE, 0 },
    { "copilot", "Copilot CLI", L".copilot", L".copilot\\hooks\\cozy-train.json", "Otis", 3, 1, 0xe9c04a, 0, NONE, 0 },
    { "cursor", "Cursor", L".cursor", L".cursor\\hooks.json", "Biscuit", 2, 0, 0xd9654f, 0, NONE, 0 },
    { "gemini", "Gemini CLI", L".gemini", L".gemini\\settings.json", "Clementine", 2, 3, 0xf29ab0, 0, NONE, 0 },
    { "other", "Anything else", 0, 0, "Stowaway", 0, 2, 0x9a6bb0, 0, NONE, 0 } };
static const char *KINDS[] = { "Sprout", "Cat", "Fox", "Owl" }, *HATS[] = { "None", "Cap", "Beanie", "Flower", "Headphones" }, *PLACES[] = { "left", "middle", "right" }, *SIZES[] = { "small", "medium", "large", "huge" };
static struct { uint32_t car, eng; int lights, cat, flag, place, size; } look_ = { 0xa9524a, 0x3f766d, 1, 0, 0, 2, 1 };
static int pick(const char *s, const char **l, int n, int old) { for (int i = 0; i < n; i++) if (!strcmp(s, l[i])) return i; return old; }

/* ---------- small files ---------- */
static char *slurp(const wchar_t *p, DWORD *len) {
    HANDLE h = CreateFileW(p, GENERIC_READ, 7, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD n = GetFileSize(h, 0), got = 0; char *b = n < 4000000 ? malloc(n + 1) : 0; if (b) { ReadFile(h, b, n, &got, 0); b[got] = 0; if (len) *len = got; }
    CloseHandle(h); return b;
}
static void spill(const wchar_t *name, const char *text) {     /* write next to it, then swap in: never leaves half a file */
    wchar_t p[MAX_PATH + 32], t[MAX_PATH + 32]; DWORD n; swprintf(p, MAX_PATH + 32, L"%ls\\%ls", data, name); swprintf(t, MAX_PATH + 32, L"%ls.new", p);
    HANDLE h = CreateFileW(t, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); if (h == INVALID_HANDLE_VALUE) return;
    BOOL ok = WriteFile(h, text, strlen(text), &n, 0) && n == strlen(text); CloseHandle(h);
    if (!ok || !MoveFileExW(t, p, MOVEFILE_REPLACE_EXISTING)) DeleteFileW(t);
}
static void homefile(wchar_t *p, const wchar_t *rest) { wchar_t h[MAX_PATH] = L""; GetEnvironmentVariableW(L"USERPROFILE", h, MAX_PATH); swprintf(p, MAX_PATH * 2, L"%ls\\%ls", h, rest); }
static void check_links(void) {
    for (int i = 0; i < OTHER; i++) { wchar_t p[MAX_PATH * 2]; homefile(p, crew[i].file); char *b = slurp(p, 0); crew[i].linked = b && strstr(b, "cozy-train.exe"); free(b); }
}
static double last_heard(int i) {
    wchar_t p[MAX_PATH + 32]; WIN32_FILE_ATTRIBUTE_DATA d; swprintf(p, MAX_PATH + 32, L"%ls\\events\\%hs.seen", data, crew[i].id);
    return GetFileAttributesExW(p, GetFileExInfoStandard, &d) ? unixtime(d.ftLastWriteTime) : 0;
}

/* ---------- settings.txt: anything it does not understand is ignored ---------- */
static void read_settings(char *t) {
    for (char *l = strtok(t, "\r\n"); l; l = strtok(0, "\r\n")) {
        char *v = strchr(l, '='); if (!v) continue;
        *v++ = 0; uint32_t c;
        if (!strcmp(l, "car") && sscanf(v, "%6x", &c) == 1) look_.car = c;
        if (!strcmp(l, "eng") && sscanf(v, "%6x", &c) == 1) look_.eng = c;
        if (!strcmp(l, "lights")) look_.lights = *v == '1';
        if (!strcmp(l, "cat")) look_.cat = *v == '1';
        if (!strcmp(l, "flag")) look_.flag = *v == '1';
        if (!strcmp(l, "place")) look_.place = pick(v, PLACES, 3, look_.place);
        if (!strcmp(l, "size")) look_.size = pick(v, SIZES, 4, look_.size);
        for (int i = 0; i < AGENTS; i++) if (!strcmp(l, crew[i].id)) {
            char k[16], h[16], n[64]; if (sscanf(v, "%15[^,],%6x,%15[^,],%63[^\n]", k, &c, h, n) != 4) continue;
            crew[i].kind = pick(k, KINDS, 4, crew[i].kind); crew[i].hat = pick(h, HATS, 5, crew[i].hat); crew[i].scarf = c;
            char *o = crew[i].name; for (char *s = n; *s; s++) if ((unsigned char)*s >= ' ' && *s != '"' && *s != '\\') *o++ = *s;
            *o = 0;
        }
    }
}
static void save_settings(void) {
    char b[2048]; int n = sprintf(b, "place=%s\nsize=%s\ncar=%06x\neng=%06x\nlights=%d\ncat=%d\nflag=%d\n", PLACES[look_.place], SIZES[look_.size], look_.car, look_.eng, look_.lights, look_.cat, look_.flag);
    for (int i = 0; i < AGENTS; i++) n += sprintf(b + n, "%s=%s,%06x,%s,%s\n", crew[i].id, KINDS[crew[i].kind], crew[i].scarf, HATS[crew[i].hat], crew[i].name);
    spill(L"settings.txt", b);
}

/* ---------- journal.txt: seconds on the move, finished jobs, longest trip. Seven days and a total. ---------- */
static struct { int day, secs, cups, trip; } days[7]; static long total_secs; static int trip, unsaved;
static int today(void) { SYSTEMTIME s; FILETIME f; GetLocalTime(&s); SystemTimeToFileTime(&s, &f); return (int)(unixtime(f) / 86400); }
static void read_journal(char *t) {
    for (char *l = strtok(t, "\r\n"); l; l = strtok(0, "\r\n")) {
        int d, s, c, r; if (sscanf(l, "total %ld", &total_secs) == 1) continue;
        if (sscanf(l, "%d %d %d %d", &d, &s, &c, &r) == 4 && d > 0) { int i = d % 7; if (d > days[i].day) { days[i].day = d; days[i].secs = s; days[i].cups = c; days[i].trip = r; } }
    }
}
static void save_journal(void) {
    if (!unsaved) return;
    unsaved = 0;
    char b[512]; int n = sprintf(b, "total %ld\n", total_secs); for (int i = 0; i < 7; i++) if (days[i].day) n += sprintf(b + n, "%d %d %d %d\n", days[i].day, days[i].secs, days[i].cups, days[i].trip);
    spill(L"journal.txt", b);
}
static void note(int moving, int cups) {      /* called every 2 seconds */
    int d = today(), i = d % 7; if (days[i].day != d) { days[i].day = d; days[i].secs = days[i].cups = days[i].trip = 0; }
    if (moving) { trip += 2; total_secs += 2; days[i].secs += 2; if (trip > days[i].trip) days[i].trip = trip; } else trip = 0;
    days[i].cups += cups; if (moving || cups) unsaved = 1;
}
static void load(void) {
    wchar_t p[MAX_PATH + 32]; char *b;
    swprintf(p, MAX_PATH + 32, L"%ls\\settings.txt", data); if ((b = slurp(p, 0))) { read_settings(b); free(b); }
    swprintf(p, MAX_PATH + 32, L"%ls\\journal.txt", data); if ((b = slurp(p, 0))) { read_journal(b); free(b); }
    check_links();
}

/* ---------- the station window ---------- */
static volatile LONG at_station, leaving; static HANDLE edge; static DWORD edge_pid; static HWND win; static int no_browser;
static CRITICAL_SECTION desk; static char token[33], host[32]; static volatile LONG64 asked;

static int run_connect(const char *id, int on) {
    wchar_t c[MAX_PATH + 200]; STARTUPINFOW s = { .cb = sizeof s }; PROCESS_INFORMATION p; DWORD code = 1;
    swprintf(c, MAX_PATH + 200, L"powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"%ls\\connect.ps1\" -Only %hs%ls", here, id, on ? L"" : L" -Remove");
    if (!CreateProcessW(0, c, 0, 0, 0, CREATE_NO_WINDOW, 0, here, &s, &p)) return 0;
    if (WaitForSingleObject(p.hProcess, 30000) == WAIT_OBJECT_0) GetExitCodeProcess(p.hProcess, &code);
    CloseHandle(p.hThread); CloseHandle(p.hProcess); return !code;
}
static int state_json(char *o) {
    int n = sprintf(o, "{\"place\":\"%s\",\"size\":\"%s\",\"car\":\"#%06x\",\"eng\":\"#%06x\",\"lights\":%d,\"cat\":%d,\"flag\":%d,\"agents\":[", PLACES[look_.place], SIZES[look_.size], look_.car, look_.eng, look_.lights, look_.cat, look_.flag);
    for (int i = 0; i < AGENTS; i++) {
        Agent *a = &crew[i]; wchar_t p[MAX_PATH * 2]; int found = 1; if (a->folder) { homefile(p, a->folder); found = GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
        double h = last_heard(i); int m = a->mood;
        n += sprintf(o + n, "%s{\"id\":\"%s\",\"tool\":\"%s\",\"name\":\"%s\",\"kind\":\"%s\",\"scarf\":\"#%06x\",\"hat\":\"%s\",\"found\":%d,\"linked\":%d,\"heard\":%.0f,\"mood\":\"%s\"}",
            i ? "," : "", a->id, a->tool, a->name, KINDS[a->kind], a->scarf, HATS[a->hat], found, a->linked, h ? fmax(0, now() - h) : -1, m == NONE ? "" : NAMES[m]);
    }
    int d = today(), s = 0, c = 0, t = 0; for (int i = 0; i < 7; i++) if (days[i].day > d - 7) { s += days[i].secs; c += days[i].cups; if (days[i].trip > t) t = days[i].trip; }
    return n + sprintf(o + n, "],\"miles\":%d,\"cups\":%d,\"trip\":%d,\"total\":%ld}", s / 60, c, t / 60, total_secs / 60);
}
static void reply(SOCKET s, const char *status, const char *type, const char *body, int len) {
    char h[400]; int n = sprintf(h, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
        "Referrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'self' 'unsafe-inline'; img-src data:; frame-ancestors 'none'\r\n\r\n", status, type, len);
    send(s, h, n, 0); for (int at = 0; at < len; at += n) if ((n = send(s, body + at, len - at, 0)) <= 0) break;
}
static DWORD WINAPI serve(void *x) {
    SOCKET s = (SOCKET)x; static char o[8192]; char q[8192], *body = 0; int n = 0, k, want = 0, right_host = 0; DWORD wait = 5000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&wait, sizeof wait); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char *)&wait, sizeof wait);
    while (n < (int)sizeof q - 1 && (k = recv(s, q + n, sizeof q - 1 - n, 0)) > 0) {
        n += k; q[n] = 0;
        if (!body && (body = strstr(q, "\r\n\r\n"))) { body += 4; for (char *l = q; l && l < body; l = strstr(l, "\r\n"), l = l ? l + 2 : 0) if (!_strnicmp(l, "content-length:", 15)) want = atoi(l + 15); else if (!_strnicmp(l, "host: ", 6)) right_host = !strncmp(l + 6, host, strlen(host)) && l[6 + strlen(host)] == '\r'; }
        if (body && (want < 0 || n - (body - q) >= want)) break;
    }
    char m[8] = "", path[128] = "";
    if (body && want >= 0 && n - (body - q) >= want && sscanf(q, "%7s %127s", m, path) == 2 && right_host && path[0] == '/' && !strncmp(path + 1, token, 32) && path[33] == '/') {
        char *r = path + 34; int post = !strcmp(m, "POST"); InterlockedExchange64(&asked, GetTickCount64()); EnterCriticalSection(&desk);
        if (!post && !*r) { wchar_t p[MAX_PATH + 32]; DWORD len = 0; swprintf(p, MAX_PATH + 32, L"%ls\\station.html", here); char *f = slurp(p, &len); if (f) reply(s, "200 OK", "text/html; charset=utf-8", f, len); else reply(s, "404 Not Found", "text/plain", "station.html is missing", 23); free(f); }
        else if (post && !strcmp(r, "ticket")) {
            char id[16] = ""; int on = 0, ok = 0; sscanf(body, "%15s %d", id, &on);
            for (int i = 0; i < OTHER; i++) if (!strcmp(id, crew[i].id)) {
                run_connect(id, on); check_links(); ok = crew[i].linked == on;
                if (ok && !on) { wchar_t p[MAX_PATH + 32]; swprintf(p, MAX_PATH + 32, L"%ls\\events\\%hs.seen", data, id); DeleteFileW(p); }
            }
            reply(s, ok ? "200 OK" : "409 Conflict", "application/json", o, state_json(o));
        }
        else if (post && !strcmp(r, "save")) { read_settings(body); save_settings(); reply(s, "200 OK", "application/json", o, state_json(o)); }
        else if (post && !strcmp(r, "depart")) { reply(s, "200 OK", "text/plain", "ok", 2); InterlockedExchange(&leaving, 1); }
        else if (!post && !strcmp(r, "state")) reply(s, "200 OK", "application/json", o, state_json(o));
        else reply(s, "404 Not Found", "text/plain", "no", 2);
        LeaveCriticalSection(&desk);
    } else if (n) reply(s, "403 Forbidden", "text/plain", "no", 2);
    shutdown(s, SD_SEND); closesocket(s); return 0;
}
static BOOL CALLBACK each_window(HWND h, LPARAM front) {
    DWORD p; wchar_t c[32]; GetWindowThreadProcessId(h, &p); if (p != edge_pid || !IsWindowVisible(h) || !GetClassNameW(h, c, 32) || wcsncmp(c, L"Chrome_WidgetWin", 16)) return 1;
    if (front) { if (IsIconic(h)) ShowWindow(h, SW_RESTORE); SetForegroundWindow(h); } else PostMessageW(h, WM_CLOSE, 0, 0);
    return 1;
}
static void close_station(void) { if (edge) EnumWindows(each_window, 0); }
static void launch(const char *url) {
    wchar_t e[MAX_PATH] = L"", c[2048]; DWORD n = sizeof e; STARTUPINFOW s = { .cb = sizeof s }; PROCESS_INFORMATION p;
    if (no_browser) { char u[128]; sprintf(u, "%s", url); spill(L"station-url.txt", u); return; }
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\msedge.exe", 0, RRF_RT_REG_SZ, 0, e, &n) == ERROR_SUCCESS) {
        RECT a; SystemParametersInfoW(SPI_GETWORKAREA, 0, &a, 0); double z = GetDpiForSystem() / 96.0; int w = 1280, h = 760, aw = (a.right - a.left) / z, ah = (a.bottom - a.top) / z; if (w > aw) w = aw; if (h > ah) h = ah;
        swprintf(c, 2048, L"\"%ls\" --app=%hs --user-data-dir=\"%ls\\station-window\" --window-size=%d,%d --window-position=%d,%d --no-first-run --no-default-browser-check --disable-extensions --disable-sync --disable-background-mode",
            e, url, data, w, h, (int)(a.left / z) + (aw - w) / 2, (int)(a.top / z) + (ah - h) / 2);
        if (CreateProcessW(e, c, 0, 0, 0, 0, 0, 0, &s, &p)) { CloseHandle(p.hThread); edge_pid = p.dwProcessId; edge = p.hProcess; return; }
    }
    wchar_t u[128]; swprintf(u, 128, L"%hs", url); ShellExecuteW(0, L"open", u, 0, 0, SW_SHOWNORMAL);      /* no Edge: use the normal browser */
}
static DWORD WINAPI station(void *x) {
    (void)x; WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); SOCKET l = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in a = { .sin_family = AF_INET }; int n = sizeof a; char url[128];
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (l != INVALID_SOCKET && !bind(l, (struct sockaddr *)&a, sizeof a) && !listen(l, 16) && !getsockname(l, (struct sockaddr *)&a, &n)) {
        for (int i = 0; i < 4; i++) { unsigned v; rand_s(&v); sprintf(token + i * 8, "%08x", v); }
        sprintf(host, "127.0.0.1:%d", ntohs(a.sin_port)); sprintf(url, "http://%s/%s/", host, token);
        InterlockedExchange64(&asked, GetTickCount64()); launch(url);
        while (!leaving) {
            fd_set f; FD_ZERO(&f); FD_SET(l, &f); struct timeval t = { 0, 400000 };
            if (select(0, &f, 0, 0, &t) > 0) { SOCKET s = accept(l, 0, 0); if (s != INVALID_SOCKET) { HANDLE h = CreateThread(0, 0, serve, (void *)s, 0, 0); if (h) CloseHandle(h); else closesocket(s); } }
            if (edge ? WaitForSingleObject(edge, 0) == WAIT_OBJECT_0 : GetTickCount64() - asked > 150000) break;      /* window closed */
        }
        Sleep(200); close_station();
    }
    closesocket(l); if (edge) { WaitForSingleObject(edge, 5000); CloseHandle(edge); edge = 0; edge_pid = 0; }
    WSACleanup(); InterlockedExchange(&leaving, 0); InterlockedExchange(&at_station, 0); PostMessageW(win, WM_APP + 1, 0, 0); return 0;
}
static void open_station(void) {
    if (InterlockedExchange(&at_station, 1)) { EnumWindows(each_window, 1); return; }
    check_links(); HANDLE h = CreateThread(0, 0, station, 0, 0, 0); if (h) CloseHandle(h); else at_station = 0;
}
