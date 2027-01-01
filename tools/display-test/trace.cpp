// Passive tracer: logs P-state, foreground process, display mode and limit-nvpstate
// start/exit changes with timestamps. Never sets anything. Usage: trace.exe <max seconds> [runs]
// Stops early once [runs] launches of the app or the test have started and exited.
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "nvapi.h"
static FILE* out;
static void line(const char* k, const std::string& v) {
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(out, "%02d:%02d:%02d.%03d  %-8s %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, k, v.c_str()); fflush(out);
}
static std::string fg() {
    DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    HANDLE h = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
    char p[MAX_PATH] = "?"; DWORD n = MAX_PATH;
    if (h) { if (!QueryFullProcessImageNameA(h, 0, p, &n)) strcpy(p, "?"); CloseHandle(h); }
    const char* s = strrchr(p, '\\'); return s ? s + 1 : p;
}
static std::string apps() {
    std::string r; PROCESSENTRY32 e; e.dwSize = sizeof e; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    for (BOOL ok = Process32First(s, &e); ok; ok = Process32Next(s, &e))
        if (!_strnicmp(e.szExeFile, "limit-nvpstate", 14) || !_stricmp(e.szExeFile, "display-test.exe"))
            r += std::string(e.szExeFile) + ":" + std::to_string(e.th32ProcessID) + " ";
    CloseHandle(s); return r.empty() ? "none" : r;
}
static std::string modes() {
    std::string r; for (int i = 1; i <= 4; i++) { char n[16]; sprintf(n, "\\\\.\\DISPLAY%d", i); DEVMODEA m = {}; m.dmSize = sizeof m;
        if (EnumDisplaySettingsA(n, ENUM_CURRENT_SETTINGS, &m)) { char b[64]; sprintf(b, "%d:%lux%lu@%lu ", i, m.dmPelsWidth, m.dmPelsHeight, m.dmDisplayFrequency); r += b; } }
    return r;
}
int main(int c, char** v) {
    out = fopen("trace.log", "ab"); NvAPI_Initialize();
    NvPhysicalGpuHandle g[64] = {}; NvU32 n = 0; NvAPI_EnumPhysicalGPUs(g, &n);
    std::string lp, lf, la, lm; const ULONGLONG end = GetTickCount64() + (c > 1 ? atoi(v[1]) : 60) * 1000ull;
    const int want = c > 2 ? atoi(v[2]) : 0; int done = 0;
    line("trace", "start");
    for (unsigned i = 0; GetTickCount64() < end; i++) {
        NV_GPU_PERF_PSTATE_ID ps; std::string p = NvAPI_GPU_GetCurrentPstate(g[0], &ps) ? "err" : "P" + std::to_string((int)ps);
        if (p != lp) line("pstate", lp = p);
        std::string f = fg(); if (f != lf) line("fg", lf = f);
        if (i % 4 == 0) { std::string a = apps(); if (a != la) { if (a == "none" && !la.empty()) done++; line("proc", la = a); } }
        if (want && done >= want) { Sleep(1000); break; }
        if (i % 20 == 0) { std::string m = modes(); if (m != lm) line("modes", lm = m); }
        Sleep(3);
    }
    line("trace", "end"); return 0;
}
