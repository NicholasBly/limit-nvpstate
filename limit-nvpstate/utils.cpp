#include <utils.h>
#include <log.h>

#include <Shlwapi.h>
#include <tlhelp32.h>
#include <vector>

namespace {

constexpr wchar_t TASK_NAME[] = L"limit-nvpstate";

// Pre-5.3.1 startup entries. Kept only so they can be found and removed. 5.2.1
// and earlier wrote to the 32-bit view (Wow6432Node), later versions to the
// 64-bit one, and Windows runs both at sign-in. Each has an enabled/disabled flag
// that Task Manager keeps; a stale "disabled" would otherwise outlive its entry.
constexpr wchar_t KEY_PATH_RUN[]        = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t KEY_PATH_APPROVED[]   = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
constexpr wchar_t KEY_PATH_APPROVED32[] = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run32";
constexpr wchar_t KEY_NAME_RUN[]        = L"limit-nvpstate";

bool runValueExists(REGSAM view) {
    HKEY hKey = nullptr;

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, KEY_PATH_RUN, 0, KEY_QUERY_VALUE | view, &hKey) != ERROR_SUCCESS) {
        return false;
    }

    const LSTATUS result = RegQueryValueExW(hKey, KEY_NAME_RUN, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(hKey);

    return result == ERROR_SUCCESS;
}

bool legacyRunEntryExists() {
    return runValueExists(KEY_WOW64_64KEY) || runValueExists(KEY_WOW64_32KEY);
}

void deleteRunValue(const wchar_t* path, REGSAM view) {
    HKEY hKey = nullptr;

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_SET_VALUE | view, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, KEY_NAME_RUN);
        RegCloseKey(hKey);
    }
}

void removeLegacyRunEntries() {
    deleteRunValue(KEY_PATH_RUN,        KEY_WOW64_64KEY);
    deleteRunValue(KEY_PATH_RUN,        KEY_WOW64_32KEY);
    deleteRunValue(KEY_PATH_APPROVED,   KEY_WOW64_64KEY);
    deleteRunValue(KEY_PATH_APPROVED32, KEY_WOW64_64KEY);
}

// Runs %SystemRoot%\System32\schtasks.exe without a console window and returns
// its exit code, or -1 if it could not be started or did not finish in time.
int runSchtasks(const std::wstring& arguments) {
    wchar_t systemDir[MAX_PATH];
    const UINT length = GetSystemDirectoryW(systemDir, MAX_PATH);

    if (length == 0 || length >= MAX_PATH) {
        return -1;
    }

    const std::wstring exe = std::wstring(systemDir) + L"\\schtasks.exe";

    // CreateProcessW may write to the command-line buffer, so it must be mutable.
    std::wstring commandLine = L"\"" + exe + L"\" " + arguments;
    commandLine.push_back(L'\0');

    STARTUPINFOW        startupInfo = {};
    PROCESS_INFORMATION processInfo = {};
    startupInfo.cb = sizeof(startupInfo);

    if (!CreateProcessW(exe.c_str(), commandLine.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startupInfo, &processInfo)) {
        LOG(L"error: could not start schtasks.exe (%lu)\n", GetLastError());
        return -1;
    }

    CloseHandle(processInfo.hThread);

    DWORD exitCode = static_cast<DWORD>(-1);

    if (WaitForSingleObject(processInfo.hProcess, 15000) == WAIT_OBJECT_0) {
        GetExitCodeProcess(processInfo.hProcess, &exitCode);
    } else {
        TerminateProcess(processInfo.hProcess, 1);
    }

    CloseHandle(processInfo.hProcess);

    return static_cast<int>(exitCode);
}

std::wstring xmlEscape(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size());

    for (const wchar_t c : text) {
        switch (c) {
            case L'&':  out += L"&amp;";  break;
            case L'<':  out += L"&lt;";   break;
            case L'>':  out += L"&gt;";   break;
            case L'"':  out += L"&quot;"; break;
            case L'\'': out += L"&apos;"; break;
            default:    out += c;         break;
        }
    }

    return out;
}

// DOMAIN\user of the signed-in user. Empty if it cannot be determined, in which
// case the task is created without a user filter on the trigger.
std::wstring currentUserName() {
    wchar_t domain[256] = {};
    wchar_t user[256]   = {};

    const DWORD userLength   = GetEnvironmentVariableW(L"USERNAME", user, 256);
    const DWORD domainLength = GetEnvironmentVariableW(L"USERDOMAIN", domain, 256);

    if (userLength == 0 || userLength >= 256) {
        return std::wstring();
    }

    if (domainLength == 0 || domainLength >= 256) {
        return user;
    }

    return std::wstring(domain) + L"\\" + user;
}

// Task definition. Notable differences from what `schtasks /Create /SC ONLOGON`
// produces on its own:
//   ExecutionTimeLimit PT0S  -- the default (PT72H) would kill the tray app after
//                               three days of uptime
//   DisallowStartIfOnBatteries / StopIfGoingOnBatteries false -- the defaults
//                               would never start it, or stop it, on a laptop
//   RunLevel HighestAvailable -- starts elevated without a UAC prompt
//   Priority 6               -- normal; the task default (7) is below normal
std::wstring buildTaskXml() {
    const std::wstring programPath = getProgramPath();
    const std::wstring directory   = getProgramDirectory();
    const std::wstring user        = xmlEscape(currentUserName());

    std::wstring xml;
    xml += L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n";
    xml += L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\r\n";
    xml += L"  <RegistrationInfo><Description>Starts limit-nvpstate at sign-in</Description></RegistrationInfo>\r\n";
    xml += L"  <Triggers><LogonTrigger><Enabled>true</Enabled>";
    if (!user.empty()) {
        xml += L"<UserId>" + user + L"</UserId>";
    }
    xml += L"</LogonTrigger></Triggers>\r\n";
    xml += L"  <Principals><Principal id=\"Author\">";
    if (!user.empty()) {
        xml += L"<UserId>" + user + L"</UserId>";
    }
    xml += L"<LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>\r\n";
    xml += L"  <Settings>"
           L"<MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"
           L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
           L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
           L"<AllowHardTerminate>true</AllowHardTerminate>"
           L"<StartWhenAvailable>false</StartWhenAvailable>"
           L"<IdleSettings><StopOnIdleEnd>false</StopOnIdleEnd><RestartOnIdle>false</RestartOnIdle></IdleSettings>"
           L"<AllowStartOnDemand>true</AllowStartOnDemand>"
           L"<Enabled>true</Enabled>"
           L"<Hidden>false</Hidden>"
           L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit>"
           L"<Priority>6</Priority>"
           L"</Settings>\r\n";
    xml += L"  <Actions Context=\"Author\"><Exec>"
           L"<Command>" + xmlEscape(programPath) + L"</Command>"
           L"<WorkingDirectory>" + xmlEscape(directory) + L"</WorkingDirectory>"
           L"</Exec></Actions>\r\n";
    xml += L"</Task>\r\n";

    return xml;
}

// schtasks /XML expects UTF-16 with a byte-order mark.
bool writeUtf16File(const std::wstring& path, const std::wstring& text) {
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);

    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }

    const wchar_t bom     = 0xFEFF;
    DWORD         written = 0;

    BOOL ok = WriteFile(hFile, &bom, sizeof(bom), &written, nullptr);

    if (ok) {
        const DWORD bytes = static_cast<DWORD>(text.size() * sizeof(wchar_t));
        ok = WriteFile(hFile, text.data(), bytes, &written, nullptr) && written == bytes;
    }

    CloseHandle(hFile);
    return ok != 0;
}

// Fallback for processes that refuse OpenProcess, which anti-cheat drivers can
// do for a game's own process. A full snapshot is slow, so it only runs when
// the fast path has already failed.
bool getProcessNameFromSnapshot(DWORD pid, wchar_t* out, size_t cch) {
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);

    if (hSnapshot == INVALID_HANDLE_VALUE) {
        return false;
    }

    PROCESSENTRY32W entry = {};
    entry.dwSize          = sizeof(entry);

    bool found = false;

    if (Process32FirstW(hSnapshot, &entry)) {
        do {
            if (entry.th32ProcessID == pid) {
                found = wcscpy_s(out, cch, entry.szExeFile) == 0;
                break;
            }
        } while (Process32NextW(hSnapshot, &entry));
    }

    CloseHandle(hSnapshot);
    return found;
}

bool getProcessNameFromHandle(DWORD pid, wchar_t* out, size_t cch) {
    HANDLE hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);

    if (!hProcess) {
        return false;
    }

    bool ok = false;

    wchar_t fullPath[MAX_PATH];
    DWORD   size = MAX_PATH;

    if (QueryFullProcessImageNameW(hProcess, 0, fullPath, &size)) {
        ok = wcscpy_s(out, cch, PathFindFileNameW(fullPath)) == 0;
    } else if (GetLastError() == ERROR_INSUFFICIENT_BUFFER) {
        // Rare: paths longer than MAX_PATH.
        std::vector<wchar_t> buffer(32768);
        size = static_cast<DWORD>(buffer.size());

        if (QueryFullProcessImageNameW(hProcess, 0, buffer.data(), &size)) {
            ok = wcscpy_s(out, cch, PathFindFileNameW(buffer.data())) == 0;
        }
    }

    CloseHandle(hProcess);
    return ok;
}

} // namespace

std::wstring getProgramPath() {
    std::wstring path(MAX_PATH, L'\0');

    for (;;) {
        const DWORD written = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));

        if (written == 0) {
            return std::wstring();
        }

        if (written < path.size()) {
            path.resize(written);
            return path;
        }

        if (path.size() >= 32768) {
            return std::wstring();
        }

        path.resize(path.size() * 2);
    }
}

std::wstring getProgramDirectory() {
    std::wstring path = getProgramPath();

    const size_t separator = path.find_last_of(L"\\/");

    if (separator == std::wstring::npos) {
        return std::wstring();
    }

    path.resize(separator);
    return path;
}

const wchar_t* getBaseName(const wchar_t* fullPath) {
    return fullPath ? PathFindFileNameW(fullPath) : L"";
}

bool isAddedToStartup() {
    // An old entry counts: it does start the program until it is migrated.
    return legacyRunEntryExists() || runSchtasks(std::wstring(L"/Query /TN \"") + TASK_NAME + L"\"") == 0;
}

bool addToStartup(bool isEnabled) {
    if (!isEnabled) {
        runSchtasks(std::wstring(L"/Delete /TN \"") + TASK_NAME + L"\" /F");
        removeLegacyRunEntries();
        return !isAddedToStartup();
    }

    wchar_t tempDir[MAX_PATH];
    const DWORD length = GetTempPathW(MAX_PATH, tempDir);

    if (length == 0 || length >= MAX_PATH) {
        return false;
    }

    const std::wstring xmlPath = std::wstring(tempDir) + L"limit-nvpstate-task.xml";

    if (!writeUtf16File(xmlPath, buildTaskXml())) {
        LOG(L"error: could not write the task definition\n");
        return false;
    }

    const int exitCode = runSchtasks(std::wstring(L"/Create /TN \"") + TASK_NAME + L"\" /XML \"" + xmlPath + L"\" /F");

    DeleteFileW(xmlPath.c_str());

    if (exitCode != 0) {
        LOG(L"error: schtasks /Create failed (%d)\n", exitCode);
        return false;
    }

    // Never leave both mechanisms registered: that would start two copies
    // (the second exits on the single-instance mutex, but only after racing it).
    removeLegacyRunEntries();
    return true;
}

bool migrateLegacyStartup() {
    if (!legacyRunEntryExists()) {
        return false;
    }

    return addToStartup(true);
}

bool getProcessNameByPID(DWORD pid, wchar_t* out, size_t cch) {
    if (!out || cch == 0) {
        return false;
    }

    out[0] = L'\0';

    if (pid == 0) {
        return false;
    }

    // PROCESS_QUERY_LIMITED_INFORMATION works against most protected and
    // elevated processes, and QueryFullProcessImageNameW does not need the
    // module list to be readable. When even that is refused, fall back to a
    // snapshot like the original did.
    return getProcessNameFromHandle(pid, out, cch) || getProcessNameFromSnapshot(pid, out, cch);
}

std::string wideToUtf8(const wchar_t* str) {
    if (!str || !*str) {
        return std::string();
    }

    const int size = WideCharToMultiByte(CP_UTF8, 0, str, -1, nullptr, 0, nullptr, nullptr);

    if (size <= 1) {
        return std::string();
    }

    std::string out(static_cast<size_t>(size) - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, str, -1, out.data(), size, nullptr, nullptr);
    return out;
}

std::wstring utf8ToWide(const char* str) {
    if (!str || !*str) {
        return std::wstring();
    }

    const int size = MultiByteToWideChar(CP_UTF8, 0, str, -1, nullptr, 0);

    if (size <= 1) {
        return std::wstring();
    }

    std::wstring out(static_cast<size_t>(size) - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str, -1, out.data(), size);
    return out;
}
