#pragma once

// ---------------------------------------------------------------------------
// Display recovery after a P-State limit is applied.
//
// Why this exists: the driver configures a display for the clocks in effect when
// its mode is set. A very fast mode (seen with 1440p 320 Hz next to 1080p 360 Hz
// on an RTX 3080) that was set at P0 can be unusable at P8: one display goes black
// and the other shows moving lines for as long as the limit is active, and after
// about a minute Windows may drop the NVIDIA driver. Releasing the limit recovers.
//
// It is not the clock switch itself: stepping down P3, P5, P8 fails the same way.
// Setting the mode again *while limited* fixes it, and it then survives later
// P0 <-> P8 changes. A driver reset or mode set at P0 brings the fault back.
// Measured with tools/display-test.
// ---------------------------------------------------------------------------

// Refresh-rate cycle. lowerRefreshRate() drops the fastest NVIDIA display to the
// highest refresh rate at or below 80% of its current one; restoreRefreshRate()
// puts the original back. Restoring while limited is what fixes the configuration.
// Lowering *before* the limit also avoids showing any corruption. Nothing is saved
// to the registry. GUI thread only.
//   lowerRefreshRate    false if there is no suitable mode or the change failed
//   restoreRefreshRate  no-op unless a lowered rate is still active
bool lowerRefreshRate();
void restoreRefreshRate();

// Re-applies every attached display's current mode with CDS_RESET. Did not fix the
// fault described above in testing, because the mode does not actually change. Resolution, refresh rate, position and scaling are unchanged and
// nothing is written to the registry. Returns the number of displays that could
// not be reset (0 = all succeeded).
int resetDisplayModes();

// Sends Win+Ctrl+Shift+B, the Windows "graphics driver reset" hotkey. Windows
// re-initialises the display stack (and writes a small live-kernel report to
// C:\Windows\LiveKernelReports each time). Returns false if the input could not
// be injected.
bool sendGraphicsDriverResetHotkey();
