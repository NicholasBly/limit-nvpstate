#pragma once

#include <Windows.h>
#include <string>

// ---------------------------------------------------------------------------
// Everything here is wide-char. The project builds with <CharacterSet>Unicode,
// so PROCESSENTRY32 is PROCESSENTRY32W and szExeFile is already WCHAR: the
// original converted every process name to UTF-8 and then lowercased it, which
// cost roughly four heap allocations per process per poll for no benefit.
//
// This header no longer pulls in Qt. utils.cpp previously included <QMessageBox>
// for two error paths, which dragged QtWidgets into a low-level translation
// unit and slowed every rebuild.
// ---------------------------------------------------------------------------

// Full path of the running executable. Empty string on failure.
std::wstring getProgramPath();

// Directory containing the running executable, without a trailing separator.
std::wstring getProgramDirectory();

// Returns a pointer into fullPath at the filename component. No allocation.
const wchar_t* getBaseName(const wchar_t* fullPath);

// Start-at-sign-in management, via a Task Scheduler logon task that runs with
// highest privileges. Both return false on failure rather than terminating the
// process, which is what the original did.
//
// Up to 5.3.0 this used an HKLM\...\Run value. The executable is manifested
// requireAdministrator, and Windows does not reliably launch elevated programs
// from Run keys at sign-in (it depends on the UAC prompt policy and can block
// them silently), so the checkbox could show "enabled" while nothing started.
bool isAddedToStartup();
bool addToStartup(bool isEnabled);

// Moves pre-5.3.1 Run-key entries (64-bit view, or the 32-bit one that 5.2.1 and
// earlier wrote) over to the logon task. Returns true if an old entry was found
// and successfully migrated.
bool migrateLegacyStartup();

// Writes the base filename of the image backing `pid` into `out`.
// Tries a limited-access handle first, then a process snapshot (for processes
// that refuse OpenProcess, e.g. games protected by anti-cheat).
// Returns false if neither found the process.
bool getProcessNameByPID(DWORD pid, wchar_t* out, size_t cch);

std::string  wideToUtf8(const wchar_t* str);
std::wstring utf8ToWide(const char* str);
