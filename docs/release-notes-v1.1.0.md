# FluxPhrase 1.1.0

## Text delivery hardening

- Added a Unicode SendInput channel alongside clipboard paste, including surrogate-pair handling and configurable character delay.
- Added foreground-target, elevation and remote-session detection with explicit fallback behavior and logs.
- Fixed same-integrity-level windows being misclassified as elevated targets.
- Deferred clipboard restoration so slower applications can consume the pasted phrase; restoration is skipped if the user copies something newer.
- Non-text clipboard content is never overwritten by the elevated-window fallback.
- Improved search-box text alignment, selected-row highlighting and bilingual settings text.

## Measurement and reliability

- Added optional performance instrumentation for library loading, panel creation, hotkey-to-panel latency, list rebuilding and search filtering.
- Added repeatable resource-budget and long-running stability probes using isolated fixture data.
- Fixed the stability fixture generator, steady-state sampling, warmup handling and per-run application logs.

## Verification

- Release build gate: 129 phrase-core tests and 31 text-sender tests, all passing.
- M4 automated compatibility matrix: 19 cases passing across Notepad, Edge, Chrome, VS Code, Word, Excel, cmd and PowerShell, with positive and negative samples.
- The installer contains the x64 Release binary with no third-party runtime dependency.

## Known limits

- WeChat, QQ, TIM, Windows Terminal itself, elevated windows, Remote Desktop and raw-input games still require manual verification.
- The current 5,000-phrase resource probe still exceeds three plan budgets: panel peak working set, first hotkey-to-panel latency and UI search latency. Product optimization is planned separately; this release does not claim those budgets pass.
- The 24-hour stability run is still in progress at release time. No 24-hour PASS is claimed here.
- This release publishes a stable online version manifest for future update clients; in-app automatic update is not included yet.

## Install

Download `FluxPhrase-1.1.0-setup.exe`, run it and follow the installer. Upgrading keeps `config.yaml` and `phrases.yaml`. Uninstalling also keeps those user data files.
