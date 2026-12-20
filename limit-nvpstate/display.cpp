#include <display.h>
#include <log.h>

#include <Windows.h>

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
        mode.dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY | DM_POSITION;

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
