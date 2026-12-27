/* with-train <any command>: the train moves while the command runs, then rings the bell.
   Example: with-train blender -b scene.blend -a                                          */
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
static wchar_t here[MAX_PATH];
static void report(const wchar_t *mood) {
    wchar_t c[MAX_PATH + 128]; STARTUPINFOW s = { .cb = sizeof s }; PROCESS_INFORMATION p; DWORD id = GetCurrentProcessId();
    swprintf(c, MAX_PATH + 128, L"\"%ls\\cozy-train.exe\" --hook %ls --as job --id %lu --pid %lu", here, mood, id, id);
    if (CreateProcessW(0, c, 0, 0, 0, 0, 0, 0, &s, &p)) { WaitForSingleObject(p.hProcess, 3000); CloseHandle(p.hThread); CloseHandle(p.hProcess); }
}
static BOOL WINAPI keep(DWORD e) { return e == CTRL_C_EVENT || e == CTRL_BREAK_EVENT; }   /* Ctrl+C is for the command, not for us */
int main(void) {
    GetModuleFileNameW(0, here, MAX_PATH); *wcsrchr(here, L'\\') = 0;
    wchar_t *a = GetCommandLineW(); int q = 0; for (; *a && (q || (*a != L' ' && *a != L'\t')); a++) if (*a == L'"') q = !q;
    while (*a == L' ' || *a == L'\t') a++;
    if (!*a) { puts("Usage: with-train <any command>"); return 2; }
    static wchar_t c[32768]; if (wcslen(a) > 32000) { puts("That command is too long."); return 2; }
    swprintf(c, 32768, L"cmd.exe /d /s /c \"%ls\"", a);
    STARTUPINFOW s = { .cb = sizeof s }; PROCESS_INFORMATION p; DWORD code = 1;
    report(L"work"); SetConsoleCtrlHandler(keep, 1);
    if (CreateProcessW(0, c, 0, 0, 1, 0, 0, 0, &s, &p)) { WaitForSingleObject(p.hProcess, INFINITE); GetExitCodeProcess(p.hProcess, &code); }
    report(L"done"); return (int)code;
}
