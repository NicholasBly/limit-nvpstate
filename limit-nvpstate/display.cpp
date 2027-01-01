#include <display.h>
#include <log.h>

#include <Windows.h>

#include <cwchar>

namespace {

constexpr DWORD MODE_FIELDS = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY | DM_POSITION;

// The display currently running at a lowered refresh rate, if any.
wchar_t  loweredDevice[32] = {};
DEVMODEW originalMode      = {};
DWORD    loweredRefresh    = 0;

bool setRefreshRate(const wchar_t* deviceName, DEVMODEW mode, DWORD refresh) {
    mode.dmDisplayFrequency = refresh;
    mode.dmFields           = MODE_FIELDS;

    const LONG result = ChangeDisplaySettingsExW(deviceName, &mode, nullptr, 0, nullptr);

    LOG(L"info: %s -> %lu Hz (%ld)\n", deviceName, refresh, result);
    return result == DISP_CHANGE_SUCCESSFUL;
}

} // namespace

bool lowerRefreshRate() {
    if (loweredRefresh != 0) {
        return true;
    }

    wchar_t            fastestDevice[32] = {};
    DEVMODEW           fastestMode       = {};
    unsigned long long fastestPixelRate  = 0;

    for (DWORD i = 0;; i++) {
        DISPLAY_DEVICEW device = {};
        device.cb = sizeof(device);

        if (!EnumDisplayDevicesW(nullptr, i, &device, 0)) {
            break;
        }

        // Displays on an integrated GPU are not affected by the limit.
        if ((device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) == 0 || !wcsstr(device.DeviceID, L"VEN_10DE")) {
            continue;
        }

        DEVMODEW mode = {};
        mode.dmSize = sizeof(mode);

        if (!EnumDisplaySettingsW(device.DeviceName, ENUM_CURRENT_SETTINGS, &mode)) {
            continue;
        }

        const unsigned long long pixelRate =
            static_cast<unsigned long long>(mode.dmPelsWidth) * mode.dmPelsHeight * mode.dmDisplayFrequency;

        if (pixelRate > fastestPixelRate) {
            fastestPixelRate = pixelRate;
            fastestMode      = mode;
            wcscpy_s(fastestDevice, device.DeviceName);
        }
    }

    if (fastestPixelRate == 0) {
        return false;
    }

    DWORD    target = 0;
    DEVMODEW mode   = {};
    mode.dmSize = sizeof(mode);

    for (DWORD i = 0; EnumDisplaySettingsW(fastestDevice, i, &mode); i++) {
        if (mode.dmPelsWidth == fastestMode.dmPelsWidth && mode.dmPelsHeight == fastestMode.dmPelsHeight &&
            mode.dmBitsPerPel == fastestMode.dmBitsPerPel &&
            mode.dmDisplayFrequency * 10 <= fastestMode.dmDisplayFrequency * 8 && mode.dmDisplayFrequency > target) {
            target = mode.dmDisplayFrequency;
        }
    }

    if (target < 50 || !setRefreshRate(fastestDevice, fastestMode, target)) {
        return false;
    }

    wcscpy_s(loweredDevice, fastestDevice);
    originalMode   = fastestMode;
    loweredRefresh = target;
    return true;
}

void restoreRefreshRate() {
    if (loweredRefresh == 0) {
        return;
    }

    DEVMODEW current = {};
    current.dmSize = sizeof(current);

    // Leave the display alone if something else has changed its mode meanwhile.
    if (EnumDisplaySettingsW(loweredDevice, ENUM_CURRENT_SETTINGS, &current) &&
        current.dmDisplayFrequency == loweredRefresh && current.dmPelsWidth == originalMode.dmPelsWidth &&
        current.dmPelsHeight == originalMode.dmPelsHeight) {
        // Position may have been edited in Settings; keep the current one.
        originalMode.dmPosition = current.dmPosition;
        setRefreshRate(loweredDevice, originalMode, originalMode.dmDisplayFrequency);
    }

    loweredRefresh = 0;
}

int resetDisplayModes() {
    int failures = 0;

    for (DWORD i = 0;; i++) {
        DISPLAY_DEVICEW device = {};
        device.cb = sizeof(device);

        if (!EnumDisplayDevicesW(nullptr, i, &device, 0)) {
            break;
        }

        if ((device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) == 0) {
            continue;
        }

        DEVMODEW mode = {};
        mode.dmSize = sizeof(mode);

        if (!EnumDisplaySettingsW(device.DeviceName, ENUM_CURRENT_SETTINGS, &mode)) {
            LOG(L"warn: could not read the current mode of %s\n", device.DeviceName);
            failures++;
            continue;
        }

        // Re-apply exactly what is active. CDS_RESET forces the mode set even
        // though nothing differs; without it Windows treats the call as a no-op.
        // No CDS_UPDATEREGISTRY: this is a dynamic, non-persistent change.
        mode.dmFields = MODE_FIELDS;

        const LONG result = ChangeDisplaySettingsExW(device.DeviceName, &mode, nullptr, CDS_RESET, nullptr);

        if (result != DISP_CHANGE_SUCCESSFUL) {
            LOG(L"warn: mode reset of %s failed (%ld)\n", device.DeviceName, result);
            failures++;
        } else {
            LOG(L"info: mode reset %s\n", device.DeviceName);
        }
    }

    return failures;
}

bool sendGraphicsDriverResetHotkey() {
    const WORD keys[4] = { VK_LWIN, VK_LCONTROL, VK_LSHIFT, 'B' };

    INPUT inputs[8] = {};

    // Press in order, release in reverse order, in a single SendInput call so no
    // other input can interleave and no key is ever left logically held down.
    for (int i = 0; i < 4; i++) {
        inputs[i].type       = INPUT_KEYBOARD;
        inputs[i].ki.wVk     = keys[i];

        inputs[7 - i].type       = INPUT_KEYBOARD;
        inputs[7 - i].ki.wVk     = keys[i];
        inputs[7 - i].ki.dwFlags = KEYEVENTF_KEYUP;
    }

    // The Windows key is an extended key.
    inputs[0].ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    inputs[7].ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;

    const UINT sent = SendInput(8, inputs, sizeof(INPUT));

    if (sent != 8) {
        LOG(L"warn: SendInput injected %u of 8 events (%lu)\n", sent, GetLastError());
        return false;
    }

    LOG(L"info: sent Win+Ctrl+Shift+B\n");
    return true;
}
