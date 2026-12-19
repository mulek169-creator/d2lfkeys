// d2lfkeys - BH-style filter level keys (+ / -) for D2LootFilter, D2 LoD 1.13d
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>

static char g_dir[MAX_PATH], g_ini[MAX_PATH], g_log[MAX_PATH], g_lfini[MAX_PATH];
static int  g_logging = 1, g_max = 4, g_min = 0, g_level = 1, g_method = 0; // 0=chat cmds, 1=Ctrl+R
static unsigned g_ingameRva = 0xF79E0;
static HMODULE g_d2client = 0;
static void Announce(int lvl);
static int g_kUp1, g_kUp2, g_kDn1, g_kDn2;

static void Log(const char* f, ...) {
    if (!g_logging) return;
    FILE* fp = fopen(g_log, "a"); if (!fp) return;
    va_list a; va_start(a, f); vfprintf(fp, f, a); va_end(a);
    fputc('\n', fp); fclose(fp);
}
static int Cfg(const char* k, int d) { return GetPrivateProfileIntA("d2lfkeys", k, d, g_ini); }

static bool InGame() {
    if (!g_d2client) g_d2client = GetModuleHandleA("D2Client.dll");
    if (!g_d2client) return false;
    return *(volatile DWORD*)((BYTE*)g_d2client + g_ingameRva) == 1;
}
static HWND g_wnd = 0;
static BOOL CALLBACK EnumCb(HWND h, LPARAM) {
    DWORD pid; GetWindowThreadProcessId(h, &pid);
    char cls[64]; GetClassNameA(h, cls, 64);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h) && !strcmp(cls, "Diablo II")) { g_wnd = h; return FALSE; }
    return TRUE;
}
static HWND GameWnd() { g_wnd = 0; EnumWindows(EnumCb, 0); return g_wnd; }

static void KeyTap(HWND w, WORD vk) {
    UINT sc = MapVirtualKeyA(vk, 0);
    PostMessageA(w, WM_KEYDOWN, vk, 1 | (sc << 16));
    Sleep(15);
    PostMessageA(w, WM_KEYUP, vk, 1 | (sc << 16) | 0xC0000000);
    Sleep(15);
}
static void ChatSend(HWND w, const char* s) {
    KeyTap(w, VK_RETURN); Sleep(40);
    for (; *s; ++s) { PostMessageA(w, WM_CHAR, (WPARAM)*s, 1); Sleep(8); }
    Sleep(20);
    KeyTap(w, VK_RETURN); Sleep(60);
}
static void CtrlR() {
    INPUT in[4]; memset(in, 0, sizeof in);
    for (int i = 0; i < 4; i++) in[i].type = INPUT_KEYBOARD;
    in[0].ki.wVk = VK_CONTROL; in[1].ki.wVk = 'R';
    in[2].ki.wVk = 'R'; in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].ki.wVk = VK_CONTROL; in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, in, sizeof(INPUT));
}
static void Apply(HWND w) {
    char v[16], path[64];
    sprintf(v, "%d", g_level);
    sprintf(path, "./filter_%d.filter", g_level);
    WritePrivateProfileStringA("Setting", "FilterLevel", v, g_lfini);
    WritePrivateProfileStringA("Setting", "Path", path, g_lfini);
    if (g_method == 1) CtrlR(); else ChatSend(w, "/reload");
    Announce(g_level);
    Log("applied level %d -> %s (method %d)", g_level, path, g_method);
}

static int g_announce = 1;
static void Announce(int lvl) {
    static const wchar_t* N[] = { L"Filter level 0 (none)", L"Filter level 1 (minimal)", L"Filter level 2 (moderate)", L"Filter level 3 (aggressive)" };
    if (!g_announce || !g_d2client) return;
    const wchar_t* t = N[lvl < 0 ? 0 : (lvl > 3 ? 3 : lvl)];
    typedef void (__stdcall *PrintFn)(const wchar_t*, int);
    PrintFn fn = (PrintFn)((BYTE*)g_d2client + 0x75EB0);
    __try { fn(t, 4); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("announce failed"); }
}
static bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

static DWORD WINAPI Thread(LPVOID) {
    bool prevUp = false, prevDn = false, prevEnter = false, prevEsc = false, chat = false, wasIn = false;
    ULONGLONG chatT = 0;
    while (true) {
        Sleep(16);
        bool in = InGame();
        if (in != wasIn) { chat = false; wasIn = in; Log("ingame=%d", in); }
        if (!in) continue;
        HWND fg = GetForegroundWindow(), gw = GameWnd();
        if (!gw || fg != gw) { prevUp = prevDn = true; continue; }
        bool en = Down(VK_RETURN) || Down(VK_SEPARATOR), es = Down(VK_ESCAPE);
        if (en && !prevEnter) { chat = !chat; chatT = GetTickCount64(); }
        if (es && !prevEsc) chat = false;
        prevEnter = en; prevEsc = es;
        if (chat && GetTickCount64() - chatT > 60000) chat = false; // safety
        bool up = Down(g_kUp1) || Down(g_kUp2);
        bool dn = Down(g_kDn1) || Down(g_kDn2);
        if (!chat) {
            int nl = g_level;
            if (up && !prevUp) nl++;
            if (dn && !prevDn) nl--;
            if (nl > g_max) nl = g_max;
            if (nl < g_min) nl = g_min;
            if (nl != g_level) { g_level = nl; Apply(gw); }
        }
        prevUp = up; prevDn = dn;
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD r, LPVOID) {
    if (r == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        GetModuleFileNameA(h, g_dir, MAX_PATH);
        char* p = strrchr(g_dir, '\\'); if (p) *p = 0;
        sprintf(g_ini, "%s\\d2lfkeys.ini", g_dir);
        sprintf(g_log, "%s\\d2lfkeys.log", g_dir);
        sprintf(g_lfini, "%s\\d2lootfilter.ini", g_dir);
        g_logging = Cfg("logging", 1);
        g_max = Cfg("max_level", 4); g_min = Cfg("min_level", 0);
        g_method = Cfg("method", 0);
        g_announce = Cfg("announce", 1);
        g_ingameRva = (unsigned)Cfg("ingame_rva", 0xF79E0);
        g_kUp1 = Cfg("key_up", VK_ADD); g_kUp2 = Cfg("key_up2", VK_OEM_PLUS);
        g_kDn1 = Cfg("key_down", VK_SUBTRACT); g_kDn2 = Cfg("key_down2", VK_OEM_MINUS);
        char d[MAX_PATH]; sprintf(d, "%s\\d2lootfilter.ini", g_dir);
        g_level = GetPrivateProfileIntA("Setting", "FilterLevel", 1, g_lfini);
        { char pp[64]; sprintf(pp, "./filter_%d.filter", g_level < 0 ? 0 : g_level);
          char cur[MAX_PATH]; GetPrivateProfileStringA("Setting", "Path", "", cur, MAX_PATH, g_lfini);
          if (strcmp(cur, pp)) Log("note: ini Path=%s, expected %s", cur, pp); }
        if (g_level > g_max) g_level = g_max;
        if (g_level < g_min) g_level = g_min;
        remove(g_log);
        Log("d2lfkeys loaded, level=%d max=%d method=%d", g_level, g_max, g_method);
        CreateThread(0, 0, Thread, 0, 0, 0);
    }
    return TRUE;
}
