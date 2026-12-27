/* Talking: click one of the crew or a passenger and a small bubble opens above them. The words live in stories.txt.
   Nobody ever speaks first. Clicks only count on the characters themselves; everywhere else they go through the train. */
enum { BEAR_ = 10, HUMAN_ = 11, CAT_ = 12, BW = 214, BH = 92 };
static struct { int id, x, y, w, h; } hot[12]; static int nhot, hover = -1;            /* filled in by draw() */
static struct { int trip, told, day; long secs; char flags[200]; } bear = { 1, 0, 0, 0, ";" };
static char book[32768], page_[4096], *ln[64], said[600]; static int nl, li, bear_at, chat_at[AGENTS + 20];
static int who = -1, story, shown, wide, high, bx, by, btns[2][4], asking, more; static ULONGLONG spoke;
static wchar_t rowsw[6][120]; static int nrows; static char opt[2][60], word_[24];
static HWND bub; static HDC bdc, bigdc; static uint32_t *bp, *bbig; static int bK; static HFONT font, bold;

static void hotspot(int id, int x, int y, int w, int h) { if (nhot < 12) { hot[nhot].id = id; hot[nhot].x = x; hot[nhot].y = y; hot[nhot].w = w; hot[nhot++].h = h; } }
static int hit(double x, double y) {        /* a little bigger than the drawing; the nearest one wins */
    int best = -1; double d0 = 1e9; for (int i = 0; i < nhot; i++) if (x >= hot[i].x-3 && x < hot[i].x+hot[i].w+3 && y >= hot[i].y-5 && y < hot[i].y+hot[i].h+4) { double d = fabs(x - hot[i].x - hot[i].w / 2.); if (d < d0) { d0 = d; best = hot[i].id; } }
    return best;
}

/* ---------- stories.txt and passengers.txt ---------- */
static void open_book(void) { wchar_t p[MAX_PATH + 32]; swprintf(p, MAX_PATH + 32, L"%ls\\stories.txt", here); char *b = slurp(p, 0); if (b) { strncpy(book, b, sizeof book - 1); free(b); } }
static int section(const char *name, char *out, int max, char *title) {      /* copies a section's lines; returns how many */
    char h[40]; int n = sprintf(h, "[%s]", name), k = 0, in = 0; char *o = out;
    for (char *l = book; *l;) {
        int len = strcspn(l, "\r\n"); if (*l == '[') in = !strncmp(l, h, n);
        else if (in && len && *l != '#') {
            if (!strncmp(l, "name = ", 7)) { if (title) snprintf(title, 40, "%.*s", len - 7, l + 7); }
            else if (out && k < 64 && o + len + 1 < out + max) { ln[k++] = o; memcpy(o, l, len); o[len] = 0; o += len + 1; }
            else if (!out) k++;
        }
        l += len; l += strspn(l, "\r\n");
    }
    return k;
}
static void save_bear(void) { char b[300]; sprintf(b, "bear %d %d %d %ld\nflags %s\n", bear.trip, bear.told, bear.day, bear.secs, bear.flags); spill(L"passengers.txt", b); }
static void load_bear(void) {
    wchar_t p[MAX_PATH + 32]; swprintf(p, MAX_PATH + 32, L"%ls\\passengers.txt", data); char *b = slurp(p, 0); if (!b) return;
    int t, d, y; long s; if (sscanf(b, "bear %d %d %d %ld", &t, &d, &y, &s) == 4 && t > 0 && t < 1000) { bear.trip = t; bear.told = !!d; bear.day = y; bear.secs = s; }
    char *f = strstr(b, "flags ;"); if (f) sscanf(f, "flags %199s", bear.flags);
    free(b);
}
static void next_trip(int bell) {           /* his story goes on after 20 miles and a bell, or simply the next day */
    if (!bear.told || !((bell && total_secs - bear.secs >= 1200) || today() > bear.day)) return;
    char n[24]; sprintf(n, "bear %d", bear.trip + 1); open_book(); if (!section(n, 0, 0, 0)) return;
    bear.trip++; bear.told = 0; bear_at = 0; save_bear();
}
static const char *allowed(const char *l) { /* "tea: ..." and "no tea: ..." depend on an earlier answer. NULL = skip this line */
    const char *c = strchr(l, ':'); if (!c || c - l > 23 || *l == '?') return l;
    int no = !strncmp(l, "no ", 3); char w[26], key[28]; snprintf(w, sizeof w, "%.*s", (int)(c - l) - no * 3, l + no * 3);
    sprintf(key, "=%s", w); if (!*w || strpbrk(w, " |") || !strstr(book, key)) return l;
    sprintf(key, ";%s;", w); return !!strstr(bear.flags, key) == no ? 0 : c + 1 + strspn(c + 1, " ");
}

/* ---------- the bubble ---------- */
static void box(uint32_t c, int x, int y, int w, int h) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) if (i >= 0 && j >= 0 && i < BW && j < BH) bp[j * BW + i] = X(c); }
static void words(HFONT f, COLORREF c, int x, int y, const wchar_t *s, int n) { SelectObject(bdc, f); SetTextColor(bdc, c); TextOutW(bdc, x, y, s, n); }
static int width(HFONT f, const wchar_t *s, int n) { SIZE z; SelectObject(bdc, f); GetTextExtentPoint32W(bdc, s, n, &z); return z.cx; }
static void hush(void) { if (who < 0) return; who = -1; ShowWindow(bub, SW_HIDE); }
static void paint(void) {
    char title[40] = ""; const char *sub = ""; uint32_t tint = 0xa83c32; int hx = 0; wchar_t t[80];
    if (who < AGENTS) { snprintf(title, 40, "%s", crew[who].name); sub = who == OTHER ? "" : crew[who].tool; tint = shade(crew[who].scarf, .6); } else section(who == BEAR_ ? "bear" : who == CAT_ ? "cat" : "traveller", 0, 0, title);
    for (int i = 0; i < nhot; i++) if (hot[i].id == who) hx = hot[i].x + hot[i].w / 2;
    memset(bp, 0, BW * BH * 4); int H_ = high + 6;
    box(0x6b4433, 1, 0, wide - 2, high); box(0x6b4433, 0, 1, wide, high - 2); box(0xfff6e0, 2, 1, wide - 4, high - 2); box(0xfff6e0, 1, 2, wide - 2, high - 4);
    int sx = PX + (hx - VX) * K, x0 = sx - wide * TK / 2; RECT a; SystemParametersInfoW(SPI_GETWORKAREA, 0, &a, 0); if (x0 + wide * TK > a.right - 4 * TK) x0 = a.right - 4 * TK - wide * TK; if (x0 < a.left + 4 * TK) x0 = a.left + 4 * TK;
    int tail = (sx - x0) / TK; if (tail < 8) tail = 8; if (tail > wide - 9) tail = wide - 9;
    for (int i = 0; i < 6; i++) { box(0x6b4433, tail - 6 + i, high - 1 + i, 12 - 2 * i, 1); if (i < 5) box(0xfff6e0, tail - 5 + i, high - 1 + i, 10 - 2 * i, 1); }
    GdiFlush(); SetBkMode(bdc, TRANSPARENT); int n = MultiByteToWideChar(CP_UTF8, 0, title, -1, t, 80) - 1; if (n < 0) n = 0;
    words(bold, RGB(tint >> 16, tint >> 8 & 255, tint & 255), 7, 4, t, n); int tx = 7 + width(bold, t, n) + 6; n = MultiByteToWideChar(CP_UTF8, 0, sub, -1, t, 80) - 1; if (n > 0) words(font, RGB(150, 118, 92), tx, 4, t, n);
    int left_ = shown; for (int i = 0; i < nrows && left_ > 0; i++) { int k = wcslen(rowsw[i]); words(font, RGB(67, 44, 36), 7, 18 + i * 13, rowsw[i], k < left_ ? k : left_); left_ -= k; }
    if (left_ >= 0) {
        if (asking) for (int i = 0; i < 2; i++) { int *b = btns[i]; GdiFlush(); box(0x6b4433, b[0], b[1], b[2], b[3]); box(0xffe3a3, b[0]+1, b[1]+1, b[2]-2, b[3]-2); n = MultiByteToWideChar(CP_UTF8, 0, opt[i], -1, t, 80) - 1; words(font, RGB(67, 44, 36), b[0] + 6, b[1] + 1, t, n); }
        else if (more) { GdiFlush(); for (int i = 0; i < 3; i++) box(0xa83c32, wide - 11 + i, high - 7 + i, 5 - 2 * i, 1); }
    }
    GdiFlush(); for (int j = 0; j < BH; j++) for (int i = 0; i < BW; i++) { uint32_t *p = &bp[j * BW + i]; int in = j < high ? i < wide && !((i == 0 || i == wide - 1) && (j == 0 || j == high - 1)) : *p; *p = in ? X(*p & 0xffffff) : 0; }
    if (bK != TK) { bK = TK; BITMAPINFO bi = { .bmiHeader = { sizeof(BITMAPINFOHEADER), BW*TK, -BH*TK, 1, 32, BI_RGB } }; HBITMAP b = CreateDIBSection(0, &bi, 0, (void **)&bbig, 0, 0); if (!b) { hush(); return; } DeleteObject(SelectObject(bigdc, b)); }
    for (int j = 0; j < BH; j++) { uint32_t *o = bbig + (size_t)j * TK * BW * TK, *p = o; for (int i = 0; i < BW; i++) for (int k = 0; k < TK; k++) *p++ = bp[j * BW + i]; for (int k = 1; k < TK; k++) memcpy(o + k * BW * TK, o, BW * TK * 4); }
    bx = x0; by = PY + 13 * K - H_ * TK; POINT at = { bx, by }, zero = { 0, 0 }; SIZE s = { wide * TK, H_ * TK }; BLENDFUNCTION bl = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(bub, 0, &at, &s, bigdc, &zero, 0, &bl, ULW_ALPHA); SetWindowPos(bub, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
static void say(const char *line) {
    char b[600]; snprintf(b, sizeof b, "%s", line); asking = 0; char *q = b;
    if (*b == '?') {
        q = b + 1 + strspn(b + 1, " "); char *o1 = strchr(q, '|'), *o2 = o1 ? strchr(o1 + 1, '|') : 0;
        if (o2) {
            *o1++ = 0; *o2++ = 0; asking = 1; *word_ = 0; char *e = strchr(o1, '='); if (e) { *e = 0; sscanf(e + 1, "%23s", word_); }
            char *os[2] = { o1, o2 }; for (int i = 0; i < 2; i++) { char *s = os[i] + strspn(os[i], " "); int k = strlen(s); while (k && s[k-1] == ' ') s[--k] = 0; snprintf(opt[i], sizeof opt[i], "%s", s); }
        }
    }
    snprintf(said, sizeof said, "%s", q); wchar_t w[600]; int n = MultiByteToWideChar(CP_UTF8, 0, said, -1, w, 600) - 1, i = 0, big_ = 0; if (n < 0) n = 0;
    nrows = 0; while (i < n && nrows < 4) {                                   /* wrap at spaces */
        int e = i, fit = i; while (e < n) { int k = e; while (k < n && w[k] == L' ') k++; while (k < n && w[k] != L' ') k++; if (k - i > 118 || width(font, w + i, k - i) > BW - 18) break; fit = e = k; }
        if (fit == i) { fit = i + 1; while (fit < n && fit - i < 118 && width(font, w + i, fit + 1 - i) <= BW - 18) fit++; }
        wcsncpy(rowsw[nrows], w + i, fit - i); rowsw[nrows][fit - i] = 0; int wd = width(font, rowsw[nrows], fit - i); if (wd > big_) big_ = wd;
        nrows++; i = fit; while (i < n && w[i] == L' ') i++;
    }
    wide = big_ + 22; if (wide < 112) wide = 112;
    high = 18 + nrows * 13 + 5;
    if (asking) { wchar_t o[80]; int x = 7, y = high - 2; for (int k = 0; k < 2; k++) { int m = MultiByteToWideChar(CP_UTF8, 0, opt[k], -1, o, 80) - 1, ow = width(font, o, m) + 12; if (k && x + ow > BW - 6) { x = 7; y += 18; } btns[k][0] = x; btns[k][1] = y; btns[k][2] = ow; btns[k][3] = 15; x += ow + 5; if (x > wide) wide = x + 2; } high = y + 20; }
    if (wide > BW) wide = BW;
    if (high > BH - 6) high = BH - 6;
    shown = 1; spoke = GetTickCount64(); paint();
}
static int following(int i) { for (; i < nl; i++) if (allowed(ln[i])) return i; return -1; }
static void tell_line(void) {               /* the bear's story, one line at a time */
    li = following(li); if (li < 0) { hush(); return; }
    bear_at = li; const char *l = allowed(ln[li]); more = *l == '?' || following(li + 1) >= 0; say(l);
    if (!more) { bear.told = 1; bear.day = today(); bear.secs = total_secs; save_bear(); }
}
static void agent_line(int i, char *o) {
    int m = crew[i].mood, k = chat_at[i]++; double mins = (now() - crew[i].since) / 60;
    if (m == NEED) sprintf(o, k % 2 ? "No rush. I'm over in %s when you're ready." : "I need you for a second.", i == OTHER ? "the other window" : crew[i].tool);
    else if (m == WORK) { if (k % 3 == 2) strcpy(o, "Look out the window for me. What's going by?"); else if (mins < 1) strcpy(o, "Just getting started."); else sprintf(o, k % 3 ? "%.0f minute%s in. It's going fine." : "Still working. %.0f minute%s so far.", floor(mins), mins < 2 ? "" : "s"); }
    else if (m == DONE) strcpy(o, k % 2 ? "Whenever you like, there's something to look at." : "All done! I made tea.");
    else strcpy(o, k % 2 ? "...five more minutes..." : "Zzz...");
}
static void talk(int id) {                  /* someone was clicked */
    if (who == id && shown < (int)strlen(said)) { shown = 9999; paint(); return; }
    if (who == id && story) { if (!asking) { li++; tell_line(); } return; }
    char n[24], o[300]; who = id; story = more = 0;
    if (id < AGENTS) { agent_line(id, o); say(o); return; }
    open_book();
    if (id == BEAR_) {
        if (!bear.told) { sprintf(n, "bear %d", bear.trip); nl = section(n, page_, sizeof page_, 0); if (nl) { story = 1; li = bear_at; tell_line(); return; } }
        sprintf(n, "bear after %d", bear.trip);
    } else strcpy(n, id == CAT_ ? "cat" : "traveller");
    nl = section(n, page_, sizeof page_, 0); if (!nl) { who = -1; return; }
    say(ln[chat_at[id]++ % nl]);
}
static void answer(int i) {
    if (!i && *word_ && strlen(bear.flags) + strlen(word_) + 2 < sizeof bear.flags) { char k[28]; sprintf(k, ";%s;", word_); if (!strstr(bear.flags, k)) { strcat(bear.flags, word_); strcat(bear.flags, ";"); } save_bear(); }
    asking = 0; li++; tell_line();
}
static LRESULT CALLBACK bubble(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_SETCURSOR) { SetCursor(LoadCursorW(0, (LPCWSTR)IDC_HAND)); return 1; }
    if (m != WM_LBUTTONDOWN || who < 0) return DefWindowProcW(h, m, wp, lp);
    int x = (short)LOWORD(lp) / TK, y = (short)HIWORD(lp) / TK; spoke = GetTickCount64();
    if (shown < (int)strlen(said)) { shown = 9999; paint(); }
    else if (asking) { for (int i = 0; i < 2; i++) if (x >= btns[i][0] && x < btns[i][0] + btns[i][2] && y >= btns[i][1] && y < btns[i][1] + btns[i][3]) { answer(i); break; } }
    else if (story) { li++; tell_line(); }
    else hush();
    return 0;
}
static void make_bubble(HINSTANCE inst) {
    WNDCLASSW c = { .lpfnWndProc = bubble, .hInstance = inst, .lpszClassName = L"CozyTrainBubble" }; RegisterClassW(&c);
    bub = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"CozyTrainBubble", L"", WS_POPUP, 0, 0, 1, 1, win, 0, inst, 0);
    bdc = CreateCompatibleDC(0); bigdc = CreateCompatibleDC(0); BITMAPINFO bi = { .bmiHeader = { sizeof(BITMAPINFOHEADER), BW, -BH, 1, 32, BI_RGB } }; SelectObject(bdc, CreateDIBSection(0, &bi, 0, (void **)&bp, 0, 0));
    font = CreateFontW(-11, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, NONANTIALIASED_QUALITY, 0, L"Tahoma"); bold = CreateFontW(-11, 0, 0, 0, 700, 0, 0, 0, DEFAULT_CHARSET, 0, 0, NONANTIALIASED_QUALITY, 0, L"Tahoma");
    SetTextAlign(bdc, TA_LEFT | TA_TOP);
}
/* called with every picture: is the mouse resting on someone? Returns 1 if the train should stay solid. */
static int mouse(POINT c, int over) {
    static int resting = -1, solid, down; static ULONGLONG since; ULONGLONG t = GetTickCount64();
    int id = over ? hit((double)(c.x - PX) / K + VX, (double)(c.y - PY) / K) : -1; if (id != resting) { resting = id; since = t; }
    hover = id >= 0 && (t - since >= 300 || who >= 0) ? id : -1;
    int want = hover >= 0; if (want != solid) { solid = want; LONG_PTR s = GetWindowLongPtrW(win, GWL_EXSTYLE); SetWindowLongPtrW(win, GWL_EXSTYLE, want ? s & ~WS_EX_TRANSPARENT : s | WS_EX_TRANSPARENT); }
    int press = (GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON)) & 0x8000 ? 1 : 0, fresh = press && !down; down = press;
    if (who >= 0) {
        int in = c.x >= bx && c.x < bx + wide * TK && c.y >= by && c.y < by + (high + 6) * TK;
        if ((fresh && !in && id < 0) || (!in && t - spoke > 45000)) hush();
        else if (shown < (int)strlen(said)) { shown += 2; paint(); }
    }
    return want || who >= 0;
}
