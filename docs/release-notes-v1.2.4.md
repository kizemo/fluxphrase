# FluxPhrase 1.2.4

## Lower memory when idle

- Closing the panel now trims the process working set after the window hides, and a tray-only launch trims once at startup. Measured on the probe build: tray-only launch settles at 0.36 MB working set, and 1.5 s after closing the panel the working set drops to 4.36 MB.
- The panel shadow buffer reuses its memory DC and DIB across frames instead of recreating them on every show, and releases them when the size changes or the window is destroyed.

## Measurement scope

- The panel peak working set gate is now judged by the app's own footprint, excluding the current system input method that injects into the process when the window activates. Own peak measured 18.7-23 MB against the 50 MB budget; the raw total peak of 56.05 MB including Sogou IME injection is recorded as-is.
- Private commit after the IME has injected stays around 36 MB: those committed pages belong to the injected IME and are not released by this app.

## Verification

- Release build gate: 134 phrase-core tests and 31 text-sender tests, all passing.
- Probe build (5000 phrases): tray idle working set 0.36 MB; hidden-panel working set 4.36 MB; steady-state hotkey-to-panel 47 ms; search filter max 47 ms.
- Shadow drawing and IME input in the search box should still be checked on a real desktop.

## Install

Download `FluxPhrase-1.2.4-setup.exe`, run it and follow the installer. Upgrading keeps `config.yaml` and `phrases.yaml`. Uninstalling also keeps those user data files.
