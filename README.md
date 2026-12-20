# limit-nvpstate

[![Downloads](https://img.shields.io/github/downloads/valleyofdoom/limit-nvpstate/total.svg)](https://github.com/valleyofdoom/limit-nvpstate/releases)

This program acts as a lightweight alternative to NVIDIA Inspector's "Multi-Display Power Saver" feature. The logic behind the program is to limit the GPU's P-State unless a process specified in the exceptions list is the foreground window (e.g. a video game), in which the P-State will be unlimited.

Place the program folder somewhere safe and enable "Add To Startup" in the File menu. Populate the process exclusion list with applications you do not wish P-States to be limited for while the application's window is in the foreground.

Note that closing the application by clicking "exit" in the tray menu will unlimit P-States before closing. If the program ends abruptly (ending the process in task manager), the unlimit action will not be executed when exiting.

Disclaimer: applications running in fullscreen mode (legacy flip), may not be detected when in the foreground. If this occurs, switch the unlimit trigger to running processes instead.

## Black screen / banding with high-refresh multi-monitor setups

Limiting the P-State lowers the memory clock. The driver can only change the memory clock invisibly during a vertical blanking interval, and with several high-refresh displays (for example 1440p 320 Hz + 1080p 360 Hz) there is no blanking interval that all displays share. This is why the driver keeps such setups at full memory clock by itself. When the limit forces the change anyway, one display may go black and another may show vertical banding until the display pipeline is re-initialised (Win+Ctrl+Shift+B). Running *at* the limited P-State is fine; only the transition is affected, and every limited P-State below P0 (P2, P5, P8) changes the memory clock.

**Options → Reset Displays After Limiting** recovers from this automatically:

- **Off** – default.
- **After Startup Only** – resets the displays once, shortly after the limit applied at launch.
- **After Every Limit** – resets the displays after every unlimited → limited transition (e.g. leaving a game). Rapid transitions are coalesced into one reset.

**Options → Reset Method**:

- **Graphics Driver Reset (Win+Ctrl+Shift+B)** – sends the Windows graphics reset hotkey. Windows writes a small live-kernel report to `C:\Windows\LiveKernelReports` each time.
- **Mode Reset** – re-applies every display's current mode (nothing is changed or saved). Lighter, but may not recover every setup.

**Options → Reset Displays Now** runs the selected method immediately, to check that it works on your system. The delay before an automatic reset is `display_reset_delay_ms` in config.json (default 3000, range 250–30000).

## Changelog

### 5.3.1

- **Fixed: "Add To Startup" could be enabled but the program never started.** The executable requires administrator rights, and Windows does not reliably launch elevated programs from the `HKLM\...\Run` key at sign-in. Startup now uses a Task Scheduler logon task that runs with highest privileges (no UAC prompt), has no 3-day run-time limit and is not blocked on battery power. An existing Run-key entry, and its Task Manager enabled/disabled flag, is migrated automatically the next time the program is started.
- **Added: Options menu with automatic display reset after limiting** (see above).
- **Changed: the initial state is applied in a single call.** At launch, on a trigger change and on a GPU change, the program now applies the state the trigger actually wants, instead of clamping first and unclamping a moment later when an excepted process is already running. That removes up to two memory-clock changes, each of which could disturb the displays. The call is still forced, so a limit left behind by an abruptly killed instance is corrected.
- **Changed:** `setPState` reports whether it actually moved the GPU between the limited and unlimited states.
- Version resources and About dialog updated to 5.3.1 (they still said 5.1.1 / 5.2.2).
