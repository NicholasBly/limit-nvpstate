#pragma once

// ---------------------------------------------------------------------------
// Display recovery after a P-State limit is applied.
//
// Why this exists: limiting the P-State lowers the memory clock. The driver can
// only change the memory clock invisibly inside a vertical blanking window, and
// with several high-refresh displays (e.g. 1440p 320 Hz + 1080p 360 Hz) there is
// no blanking window shared by all of them. The switch is then visible: one
// display may lose sync (black screen) and another may show banding until the
// display pipeline is re-initialised. Running *at* the limited P-State is fine;
// only the transition is affected. Re-initialising the displays after the
// switch restores a clean picture at the new clocks.
// ---------------------------------------------------------------------------

// Re-applies every attached display's current mode with CDS_RESET, forcing a real
// mode set. Resolution, refresh rate, position and scaling are unchanged and
// nothing is written to the registry. Returns the number of displays that could
// not be reset (0 = all succeeded).
int resetDisplayModes();

// Sends Win+Ctrl+Shift+B, the Windows "graphics driver reset" hotkey. Windows
// re-initialises the display stack (and writes a small live-kernel report to
// C:\Windows\LiveKernelReports each time). Returns false if the input could not
// be injected.
bool sendGraphicsDriverResetHotkey();
