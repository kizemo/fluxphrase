# FluxPhrase 1.2.2

## Tray and window fixes

- Fixed the tray right-click menu not appearing at all. The popup was created with a foreign process as its owner window, so Windows silently created no menu. The owner is now the app's own hidden tray host window.
- The tray menu now reads "Show Window", "Settings" and "Exit". The command IDs did not change.
- Removed the system square drop shadow from the panel and the three cards, so closing the panel no longer leaves a shadow band on the right and bottom edges. The soft shadow is drawn by the app itself.
- Removed a per-show system allocation: with the system drop shadow enabled, every panel show created a fresh 4.2 MB mapping block that the process never released. A single-variable A/B on one binary measured +74.022 MB over 29 show/hide cycles with the shadow and +0.844 MB without it.

## Brand icon

- The application icon is now the project logo, used for the tray, the window and the installer. The tray icon follows the system's small-icon size.
- The panel shows a 20 px brand mark at the top left, and the search field is shifted right so the two never overlap.

## Performance and stability

- The phrase list is virtualized, so rebuilding or filtering 5,000 phrases no longer inserts rows one by one. Measured on the isolated probe: list rebuild fell from 657 ms to 15 ms, and the end-to-end UI search filter from 781 ms to 16 ms.
- A 24-hour stability run of this release completed with a working-set change of -12.494 MB against a budget of +5 MB. The negative sign means the working set settled rather than grew; it is not a claim that the leak was proven absent.
- Steady-state peak working set was 60.664 MB. The panel peak budget of 50 MB is still not met and is tracked as an open item.

## Verification

- Release build gate: 129 phrase-core tests and 31 text-sender tests, all passing. The two tray single-instance cases need the production mutex name free; run them with `FLUXPHRASE_INSTANCE_NAME` set to a scratch name when an installed copy is running.
- The installer contains the x64 Release binary with no third-party runtime dependency.
- Installer size 473,149 bytes and portable exe size 1,221,120 bytes are both inside the plan budgets.

## Known limits

- The panel peak working set budget of 50 MB is still open: 60.664 MB in the 24-hour run, 61.457 MB on a warm fixture, 98.145 MB on a cold one. Work on it is deferred by decision, not abandoned.
- The first hotkey press that creates the panel is not counted against the 200 ms hotkey budget; the budget applies to steady-state reuse, which measured 78-125 ms.
- Shadow residue could not be captured with screenshots on the build machine because the capture path is blind to compositor-drawn shadows. Window-state probes show the shadow windows are gone. A visual check on your own screen is still worth doing.
- WeChat, QQ, TIM, Windows Terminal itself, elevated windows, Remote Desktop and raw-input games still require manual verification.
- The installer is unsigned, so SmartScreen may warn on first run.

## Install

Download `FluxPhrase-1.2.2-setup.exe`, run it and follow the installer. Upgrading keeps `config.yaml` and `phrases.yaml`. Uninstalling also keeps those user data files.
