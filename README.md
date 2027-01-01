# limit-nvpstate

[![Downloads](https://img.shields.io/github/downloads/valleyofdoom/limit-nvpstate/total.svg)](https://github.com/valleyofdoom/limit-nvpstate/releases)

This program acts as a lightweight alternative to NVIDIA Inspector's "Multi-Display Power Saver" feature. The logic behind the program is to limit the GPU's P-State unless a process specified in the exceptions list is the foreground window (e.g. a video game), in which the P-State will be unlimited.

Place the program folder somewhere safe and enable "Add To Startup" in the File menu. Populate the process exclusion list with applications you do not wish P-States to be limited for while the application's window is in the foreground.

Note that closing the application by clicking "exit" in the tray menu will unlimit P-States before closing. If the program ends abruptly (ending the process in task manager), the unlimit action will not be executed when exiting.

Disclaimer: applications running in fullscreen mode (legacy flip), may not be detected when in the foreground. If this occurs, switch the unlimit trigger to running processes instead.

## Per-app P-State

Each program in the exceptions list has a **Per-app** dropdown. It sets the P-State to use while that program is open but not in front (alt-tabbed, minimized, behind another window). In front, a listed program is always unlimited.

Example: add `FortniteClient-Win64-Shipping.exe` (the game itself, not the Epic launcher) and set **Per-app** to P3, with **Limit P-State** at P8:

- Fortnite in front: unlimited (P0)
- Fortnite open but behind: P3
- Fortnite closed: P8

**Default** keeps the old behaviour: with the "Process Running" trigger a running program is unlimited, with "Process Foreground" it only counts while in front. If several listed programs count at once, the fastest (lowest) P-State wins. Any row that isn't Default makes the program watch both running processes and the foreground window, whichever trigger is selected. The same fullscreen caveat applies: a game the foreground check can't see counts as behind.

## Updates

**Help → Check for Updates...** looks for a newer release on this project's GitHub releases page. It only checks when you click it. If there is one, **Update now** downloads it, installs it and restarts the program.

How the update is installed:

- A small separate program, `limit-nvpstate-updater.exe`, swaps the files once limit-nvpstate has closed. It backs up every file it replaces first.
- The new version then has to start and keep running for a few seconds. Its settings are greyed out until that check is done. If it doesn't pass, the update is undone and the previous version starts again, with a message saying why. Your settings are put back too.
- If the computer crashes or loses power in the middle, the next start of limit-nvpstate finishes undoing the update. If that can't be finished either, limit-nvpstate shows what to do and doesn't run until it's fixed. You can also run `limit-nvpstate-updater.exe` in the program folder yourself to undo an unfinished update.

**One Windows session at a time:** if limit-nvpstate is also running in another user session on this PC (Fast User Switching, Remote Desktop), close it there before you update.

**Test builds from before the updater:** early 5.3.0 development builds that installed updates by themselves can't update to a release. Download it and unzip it over the program folder instead.

**What the update trusts:** the download comes over HTTPS from this project's GitHub releases, and its SHA-256 checksum file comes from the same release. The checksum catches a broken or incomplete download. It does **not** prove who made the release: anyone who could publish a release on this GitHub account could also publish a harmful update, and it would install with administrator rights, as limit-nvpstate itself runs with them. Releases are not code-signed. If that matters to you, download releases yourself from the releases page and check them before you run them, instead of using **Update now**.

## Black screen / moving lines with very fast displays

The NVIDIA driver configures each display for the clocks in effect when its mode is set. With a very fast mode (seen with 1440p 320 Hz + 1080p 360 Hz on an RTX 3080), a configuration made at P0 can be unusable at P8: one display goes black and another shows moving lines for as long as the limit is active, and after about a minute Windows may fall back to its basic display driver. Stepping down gradually does not help. Changing the display mode *while limited* does, and the result survives later P0/P8 changes.

**Options → Reset Displays After Limiting** recovers from this automatically:

- **Off** – default.
- **After Startup Only** – resets the displays once, for the first limit after launch.
- **After Every Limit** – resets the displays after every unlimited → limited transition (e.g. leaving a game), and when the limit is sent again after sleep. Rapid transitions are coalesced into one reset.

With a **Per-app** P-State there is more than one limit. A reset done at P5 is not known to cover P8, so if the displays were last reset at a shallower limit than the one now applied, both settings reset them once more.

**Options → Reset Method**:

- **Refresh Rate Cycle** – recommended. At launch, lowers the fastest display's refresh rate, applies the limit, then restores the refresh rate. The display blinks twice, no corruption is shown, and nothing is saved. Uses the graphics driver reset if the display has no suitable lower refresh rate.
- **Graphics Driver Reset (Win+Ctrl+Shift+B)** – sends the Windows graphics reset hotkey. Windows writes a small live-kernel report to `C:\Windows\LiveKernelReports` each time.
- **Mode Reset** – re-applies every display's current mode (nothing is changed or saved). Did not fix the problem above in testing.

**Options → Reset Displays Now** runs the selected method immediately, to check that it works on your system. The delay before an automatic reset is `display_reset_delay_ms` in config.json (default 3000, range 250–30000).

If the problem returns later (a display mode change or driver reset while unlimited can bring it back), use **After Every Limit** or **Reset Displays Now** while limited.

## Changelog

### 5.4.0

- **Combined the 5.3.0 and 5.3.1 features.** 5.3.1 was built without per-app P-States and Help → Check for Updates. Both are back, together with 5.3.1's sign-in task and display resets. Per-app settings that 5.3.1 ignored in config.json apply again.
- **Fixed: black screen / moving lines after limiting, without a graphics driver reset.** Added the **Refresh Rate Cycle** reset method, now the default method (resetting itself is still off by default). Existing configs keep their method.
- **Fixed:** with **After Startup Only**, no reset happened at all if an excepted process was in the foreground at launch. It now happens at the first limit.
- **Fixed:** sign-in entries from 5.2.1 and earlier (32-bit registry view) are moved to the sign-in task too.

### 5.3.1

- **Fixed: "Add To Startup" could be enabled but the program never started.** The executable requires administrator rights, and Windows does not reliably launch elevated programs from the `HKLM\...\Run` key at sign-in. Startup now uses a Task Scheduler logon task that runs with highest privileges (no UAC prompt), has no 3-day run-time limit and is not blocked on battery power. An existing Run-key entry, and its Task Manager enabled/disabled flag, is migrated automatically the next time the program is started.
- **Added: Options menu with automatic display reset after limiting** (see above).
- **Changed: the initial state is applied in a single call.** At launch, on a trigger change and on a GPU change, the program now applies the state the trigger actually wants, instead of clamping first and unclamping a moment later when an excepted process is already running. That removes up to two memory-clock changes, each of which could disturb the displays. The call is still forced, so a limit left behind by an abruptly killed instance is corrected.
- **Changed:** `setPState` reports whether it actually moved the GPU between the limited and unlimited states.
- Version resources and About dialog updated to 5.3.1 (they still said 5.1.1 / 5.2.2).
