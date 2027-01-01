// Guided test: which condition makes the P0 -> P8 memory-clock switch break the displays?
//
//   display-test.exe          run all trials (Administrator, limit-nvpstate closed)
//   display-test.exe --fresh  the meaningful run: after a restart, before limit-nvpstate
//                             or any Win+Ctrl+Shift+B. A driver reset cures the fault for
//                             the rest of the boot, so this mode only resets at the end.
//   display-test.exe --fix    compare fixes. Before each one a direct drop (A) must be BROKEN;
//                             if it is not, a driver reset at P0 is tried to bring the fault
//                             back. A second A afterwards shows whether the fix lasts.
//   display-test.exe --hold   the app's driver calls and timing without its GUI, foreground
//                             hook or reset: limit at once, hold 15 s, ask, release
//   display-test.exe --info   print the current state; changes nothing
//
// Each trial runs in its own process, because closing and reopening limit-nvpstate
// is what brings the fault back. Mode changes are dynamic (never saved), and every
// exit path restores the modes and releases the limit.
#include <windows.h>
#include <conio.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "nvapi.h"

typedef void* (*Query)(unsigned);
typedef NvAPI_Status (*SetLimit)(NvPhysicalGpuHandle, unsigned, unsigned);

struct Display { DEVMODEW mode; wchar_t name[32]; };

static NvPhysicalGpuHandle  gpu;
static SetLimit             setLimit;
static std::vector<Display> displays;      // original modes
static size_t               fastest;       // display with the highest pixel rate
static bool                 limited, modeChanged, fresh;
static std::wstring         logPath;

static void say(const char* f, ...) {
    char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    fputs(b, stdout); fflush(stdout);
    FILE* fp = nullptr;
    if (!_wfopen_s(&fp, logPath.c_str(), L"ab") && fp) { fputs(b, fp); fclose(fp); }
}

static unsigned memMHz() {
    NV_GPU_CLOCK_FREQUENCIES c = {}; c.version = NV_GPU_CLOCK_FREQUENCIES_VER;
    if (NvAPI_GPU_GetAllClockFrequencies(gpu, &c)) return 0;
    return c.domain[NVAPI_GPU_PUBLIC_CLOCK_MEMORY].frequency / 1000;
}
static int pstate() {
    NV_GPU_PERF_PSTATE_ID p; return NvAPI_GPU_GetCurrentPstate(gpu, &p) ? -1 : (int)p;
}

static bool limit(unsigned p) {
    const int rc = setLimit(gpu, 3, p);
    if (rc) { say("   limit P%u failed, NVAPI %d\n", p, rc); return false; }
    limited = p != 0;
    Sleep(1500);
    say("   limit P%u -> now P%d, memory %u MHz\n", p, pstate(), memMHz());
    return true;
}

static bool applyMode(const Display& d, DWORD hz, DWORD flags) {
    DEVMODEW m = d.mode; m.dmDisplayFrequency = hz;
    m.dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY | DM_POSITION;
    const LONG rc = ChangeDisplaySettingsExW(d.name, &m, nullptr, flags, nullptr);
    say("   %ls -> %lu Hz (rc %ld)\n", d.name, hz, rc);
    return rc == DISP_CHANGE_SUCCESSFUL;
}
static bool setFastest(DWORD hz) {
    modeChanged = hz != displays[fastest].mode.dmDisplayFrequency;
    const bool ok = applyMode(displays[fastest], hz, 0);
    Sleep(4000);
    return ok;
}
static void restore() {
    if (limited) { setLimit(gpu, 3, 0); limited = false; Sleep(500); }
    if (modeChanged) { modeChanged = false; applyMode(displays[fastest], displays[fastest].mode.dmDisplayFrequency, 0); }
}
static BOOL WINAPI onCtrl(DWORD) { restore(); return FALSE; }

// Highest offered refresh at or below 80% of the current one.
static DWORD lowerRefresh() {
    const Display& d = displays[fastest]; DWORD best = 0; DEVMODEW m = {}; m.dmSize = sizeof m;
    for (DWORD i = 0; EnumDisplaySettingsW(d.name, i, &m); i++)
        if (m.dmPelsWidth == d.mode.dmPelsWidth && m.dmPelsHeight == d.mode.dmPelsHeight &&
            m.dmBitsPerPel == d.mode.dmBitsPerPel && m.dmDisplayFrequency * 10 <= d.mode.dmDisplayFrequency * 8 &&
            m.dmDisplayFrequency > best) best = m.dmDisplayFrequency;
    return best;
}

static void driverReset() {                 // Win+Ctrl+Shift+B, as in display.cpp
    const WORD k[4] = { VK_LWIN, VK_LCONTROL, VK_LSHIFT, 'B' }; INPUT in[8] = {};
    for (int i = 0; i < 4; i++) {
        in[i].type = in[7 - i].type = INPUT_KEYBOARD; in[i].ki.wVk = in[7 - i].ki.wVk = k[i];
        in[7 - i].ki.dwFlags = KEYEVENTF_KEYUP;
    }
    in[0].ki.dwFlags |= KEYEVENTF_EXTENDEDKEY; in[7].ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    SendInput(8, in, sizeof(INPUT)); Sleep(5000);
}

// Returns 0 good, 1 broken. Two beeps mean "judge now", so it works with a black screen.
static int judge() {
    if (fresh) Sleep(4000);                 // give a delayed fault time to appear
    while (_kbhit()) _getch();
    Beep(900, 150); Beep(1200, 150);
    printf("   >> Both screens normal: G    Black or lines: B\n");
    // Left glitching, Windows drops the NVIDIA driver after ~45 s. Release well before that.
    const ULONGLONG deadline = GetTickCount64() + 12000;
    for (;;) {
        if (fresh && !_kbhit()) {
            if (GetTickCount64() > deadline) { say("   no answer in 12 s: counted as BROKEN\n"); return 1; }
            Sleep(20); continue;
        }
        const int c = _getch();
        if (c == 'g' || c == 'G') { say("   answer: good\n"); return 0; }
        if (c == 'b' || c == 'B') {
            say("   answer: BROKEN%s\n", fresh ? "" : ", resetting");
            if (!fresh) driverReset();
            return 1;
        }
    }
}

static const char* const NAMES[] = {
    "A  direct P0->P8 at full refresh (what the app does)",
    "B  re-apply both modes at P0 first, then P8",
    "C  step down P3, P5, P8",
    "D  lower refresh, then P8",
    "E  lower refresh, P8, back to full refresh (candidate fix)",
    "F  P8, driver reset, P0, P8 again in one process",
    "G  driver reset at P0 first, then P8",
    "H  P8, then re-apply both modes while at P8 (candidate fix)",
};

static int trial(int t) {                   // 0 good, 1 broken, 2 error
    const DWORD full = displays[fastest].mode.dmDisplayFrequency, low = lowerRefresh();
    bool ok = true;
    switch (t) {
        case 0: ok = limit(8); break;
        case 1: for (auto& d : displays) ok = applyMode(d, d.mode.dmDisplayFrequency, CDS_RESET) && ok;
                Sleep(4000); ok = ok && limit(8); break;
        case 2: ok = limit(3) && limit(5) && limit(8); break;
        case 3: ok = low && setFastest(low) && limit(8); break;
        case 4: ok = low && setFastest(low) && limit(8) && setFastest(full); break;
        case 7: ok = limit(8);
                for (auto& d : displays) ok = applyMode(d, d.mode.dmDisplayFrequency, CDS_RESET) && ok;
                Sleep(4000); break;
        case 6: driverReset(); ok = limit(8); break;
        case 5: ok = limit(8); driverReset(); ok = ok && limit(0) && limit(8); break;
    }
    const int r = ok ? judge() : 2;
    restore(); Sleep(2000);
    if (fresh && r == 1) { say("   limit released, P%d. Is the picture normal again?\n", pstate()); judge(); }
    return r;
}

// A graphics reset writes LiveKernelReports\\WATCHDOG44xx\\*.dmp. Any newer than boot?
static bool resetThisBoot() {
    FILETIME now; GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER boot = { { now.dwLowDateTime, now.dwHighDateTime } };
    boot.QuadPart -= GetTickCount64() * 10000ull;
    const std::wstring root = L"C:\\Windows\\LiveKernelReports\\";
    bool found = false; WIN32_FIND_DATAW d, f;
    HANDLE hd = FindFirstFileW((root + L"WATCHDOG44*").c_str(), &d);
    if (hd == INVALID_HANDLE_VALUE) return false;
    do {
        HANDLE hf = FindFirstFileW((root + d.cFileName + L"\\*.dmp").c_str(), &f);
        if (hf == INVALID_HANDLE_VALUE) continue;
        do {
            ULARGE_INTEGER t = { { f.ftLastWriteTime.dwLowDateTime, f.ftLastWriteTime.dwHighDateTime } };
            if (t.QuadPart > boot.QuadPart) found = true;
        } while (FindNextFileW(hf, &f));
        FindClose(hf);
    } while (FindNextFileW(hd, &d));
    FindClose(hd);
    return found;
}

static bool init() {
    wchar_t path[MAX_PATH]; GetModuleFileNameW(nullptr, path, MAX_PATH);
    logPath = path; logPath = logPath.substr(0, logPath.find_last_of(L'\\')) + L"\\display-test.log";
    NvU32 n = 0; NvPhysicalGpuHandle g[NVAPI_MAX_PHYSICAL_GPUS] = {};
    if (NvAPI_Initialize() || NvAPI_EnumPhysicalGPUs(g, &n) || !n) { puts("NVAPI init failed"); return false; }
    gpu = g[0];
    Query q = (Query)GetProcAddress(GetModuleHandleW(L"nvapi64.dll"), "nvapi_QueryInterface");
    setLimit = q ? (SetLimit)q(0xFDFC7D49) : nullptr;
    unsigned long long top = 0;
    for (DWORD i = 0;; i++) {
        DISPLAY_DEVICEW dd = {}; dd.cb = sizeof dd;
        if (!EnumDisplayDevicesW(nullptr, i, &dd, 0)) break;
        if (!(dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)) continue;
        Display d = {}; d.mode.dmSize = sizeof d.mode; wcscpy_s(d.name, dd.DeviceName);
        if (!EnumDisplaySettingsW(d.name, ENUM_CURRENT_SETTINGS, &d.mode)) continue;
        const unsigned long long r = 1ull * d.mode.dmPelsWidth * d.mode.dmPelsHeight * d.mode.dmDisplayFrequency;
        if (r > top) { top = r; fastest = displays.size(); }
        displays.push_back(d);
    }
    return setLimit && !displays.empty();
}

static int hold() {
    NvAPI_ShortString name = {}; NvAPI_GPU_GetFullName(gpu, name);
    NV_GPU_PERF_PSTATES20_INFO info = {}; info.version = NV_GPU_PERF_PSTATES20_INFO_VER;
    NvAPI_GPU_GetPstates20(gpu, &info);
    const int rc = setLimit(gpu, 3, 8); limited = rc == 0;     // same order as limitnvpstate::init()
    SYSTEMTIME t; GetLocalTime(&t);
    say("\n==== HOLD %02d:%02d:%02d  limit P8 rc %d. Use the desktop normally for 15 s.\n", t.wHour, t.wMinute, t.wSecond, rc);
    if (rc) { _getch(); return 2; }
    Sleep(15000);
    say("   P%d, memory %u MHz\n", pstate(), memMHz());
    fresh = true;                                              // no driver reset before releasing
    const int r = judge(); restore(); Sleep(2000);
    if (r) { puts("   Released. If the picture is still broken press B for a driver reset, otherwise G."); fresh = false; judge(); }
    return r;
}

int main(int argc, char** argv) {
    if (!init()) return 2;
    SetConsoleCtrlHandler(onCtrl, TRUE);
    if (argc == 2 && !strcmp(argv[1], "--hold")) return hold();
    if (argc == 3 && !strcmp(argv[1], "--trial")) return trial(atoi(argv[2]));
    if (argc == 3 && !strcmp(argv[1], "--fresh-trial")) { fresh = true; return trial(atoi(argv[2])); }
    const bool fix = argc == 2 && !strcmp(argv[1], "--fix");
    fresh = fix || (argc == 2 && !strcmp(argv[1], "--fresh"));

    DWORD dyn = 0, cb = sizeof dyn;
    RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\0000",
                 L"DisableDynamicPstate", RRF_RT_REG_DWORD, nullptr, &dyn, &cb);
    say("\n==== P%d, memory %u MHz, DisableDynamicPstate=%lu\n", pstate(), memMHz(), dyn);
    for (size_t i = 0; i < displays.size(); i++)
        say("%ls %lux%lu @ %lu%s\n", displays[i].name, displays[i].mode.dmPelsWidth, displays[i].mode.dmPelsHeight,
            displays[i].mode.dmDisplayFrequency, i == fastest ? "  (refresh is varied)" : "");
    const bool wasReset = resetThisBoot();
    say("lower refresh used: %lu\nmode: %s, up %llu min, driver reset already this boot: %s\n", lowerRefresh(),
        fix ? "fix" : fresh ? "fresh" : "normal", GetTickCount64() / 60000, wasReset ? "YES" : "no");
    if (argc > 1 && !fresh) return 0;
    if (fresh && !fix && wasReset) {
        puts("A driver reset already happened this boot, so the fault is cured and this would prove nothing.\n"
             "Restart without limit-nvpstate starting, then run this again. Press any key to close.");
        _getch(); return 2;
    }

    if (HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\limit-nvpstate")) {
        CloseHandle(m); puts("Exit limit-nvpstate first (tray icon > Exit)."); _getch(); return 2;
    }
    puts("\nAbout 5 minutes. Save your work and close games.\n"
         "After TWO BEEPS press G if both screens look normal, or B if either is black or has lines.\n"
         "A short blink BEFORE the beeps is expected. Keep this window focused. Press any key to start.");
    _getch();

    const auto run = [](int t) {
        say("\n%s\n", NAMES[t]);
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring cmd = L"\"" + std::wstring(exe) + (fresh ? L"\" --fresh-trial " : L"\" --trial ") + std::to_wstring(t);
        STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {}; DWORD code = 2;
        if (CreateProcessW(exe, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            WaitForSingleObject(pi.hProcess, INFINITE); GetExitCodeProcess(pi.hProcess, &code);
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        }
        return code;
    };
    if (fix) {
        std::string sum; const char* const W[] = { "good", "BROKEN", "error" };
        for (int cand : { 4, 7, 4 }) {
            DWORD before = run(0);
            if (before == 0) { say("\nFault absent: driver reset at P0 to bring it back\n"); before = run(6); }
            if (before != 1) { sum += std::string("NOT VALID (fault absent)   ") + NAMES[cand] + "\n"; continue; }
            const DWORD with = run(cand), after = run(0);
            sum += std::string("with fix: ") + W[min(with, 2ul)] + ", next direct drop: " + W[min(after, 2ul)] + "   " + NAMES[cand] + "\n";
        }
        say("\n==== FIX RESULTS (fault present before each)\n%s", sum.c_str());
        puts("\nSaved to display-test.log. Press any key to close."); _getch(); return 0;
    }

    // Fresh: a direct drop (A) after each candidate shows whether that candidate cured
    // the boot state. Least invasive first, driver reset last.
    const std::vector<int> order = fresh ? std::vector<int>{ 0, 0, 2, 3, 0, 1, 0, 6, 0 }
                                         : std::vector<int>{ 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 0 };
    int bad[8] = {}, runs[8] = {}, err[8] = {};
    std::string summary;
    for (size_t step = 0; step < order.size(); step++) {
        const int t = order[step];
        // Not reproduced: stop before anything that could cure the boot state.
        if (fresh && step == 2 && bad[0] == 0) {
            say("\nThe direct drop did not break the displays on this boot. Stopping so the boot state stays untouched.\n");
            break;
        }
        const DWORD code = run(t);
        runs[t]++; if (code == 1) bad[t]++; else if (code) err[t]++;
        summary += std::string(code == 0 ? "good    " : code == 1 ? "BROKEN  " : "error   ") + NAMES[t] + "\n";
    }
    say("\n==== RESULTS (broken / runs)\n");
    for (int t = 0; t < 8; t++) if (runs[t]) say("%d/%d%s  %s\n", bad[t], runs[t], err[t] ? " (errors)" : "", NAMES[t]);
    say("\n==== IN ORDER\n%s", summary.c_str());
    puts("\nSaved to display-test.log. Press any key to close.");
    _getch();
    return 0;
}
