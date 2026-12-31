<p align="center">
  <a href="README.md"><img alt="English" src="https://img.shields.io/badge/English-reading-2f6feb?style=flat-square"></a>
  <a href="README.zh-CN.md"><img alt="Simplified Chinese" src="https://img.shields.io/badge/%E7%AE%80%E4%BD%93%E4%B8%AD%E6%96%87-%E9%98%85%E8%AF%BB-d0d7de?style=flat-square"></a>
  <img alt="Platform" src="https://img.shields.io/badge/platform-Windows%20x64-0078d4?style=flat-square">
  <img alt="Version" src="https://img.shields.io/badge/version-1.6.2-2ea043?style=flat-square">
  <img alt="License" src="https://img.shields.io/badge/license-MIT-8250df?style=flat-square">
</p>

<p align="center"><sub><b>English</b> · <a href="README.zh-CN.md">简体中文</a></sub></p>

<p align="center">
  <img src="docs/assets/banner.jpg" width="820" alt="FluxPhrase — Never type the same line twice: a Windows tray phrase launcher summoned with Alt + .">
</p>

# FluxPhrase

**Stop retyping the same text. Summon it with one keystroke.**

FluxPhrase is a small Windows tray app for the text you type over and over: canned replies, addresses, support templates, signatures, code snippets, emoji strings, that long ticket number. Press `Alt` + `.` anywhere, type a few letters, press `Enter` — the text lands in the app you were already working in. No window juggling, no clipboard archaeology.

<p align="center">
  <img src="docs/screenshots/en-main.png" width="760" alt="FluxPhrase phrase panel: category sidebar with the sliding indicator, search box and phrase list">
</p>

## The problem

Most of what we type every day is not new. It is the same twenty sentences, reshaped slightly, dozens of times a week. The usual fixes are unsatisfying: heavyweight text expanders that hook your keyboard globally and want an account, or clipboard managers that bury the one line you need under everything you ever copied.

FluxPhrase takes the narrow path instead. A short list of phrases **you** curate, one global hotkey, and a panel that disappears the moment you are done. Nothing runs in the background except a tray icon and one registered hotkey.

## What you get

**One hotkey, from anywhere.** `Alt` + `.` opens the panel on top of whatever you are doing. `Esc` hides it. When idle, FluxPhrase is just a tray icon.

**Search, not scrolling.** Start typing in the search box and the list narrows as you type. `↑` / `↓` moves the selection, `Enter` sends the highlighted phrase. Double-clicking a row works too.

**The text lands where your cursor is.** FluxPhrase remembers the window you came from and delivers the phrase there, in whichever of two modes fits the target app:

| Delivery mode | How it works | Pick it when |
| --- | --- | --- |
| **Clipboard paste** (default) | Puts the phrase on the clipboard, sends `Ctrl` + `V`, then puts your previous clipboard content back. If the clipboard is locked or holds something that is not text, it falls back to real keystrokes. | Almost everything. This is the fast path and the default. |
| **Type characters** | Sends the phrase as Unicode keystrokes, one character at a time. | Apps that ignore `Ctrl` + `V`, or fields that only accept typed input. |

Either way, your clipboard comes back the way you left it.

**A long list that stays short.** Group phrases into categories, create / rename / delete them, and reorder entries with *Move Up* / *Move Down* so the ones you use most sit at the top. Editing a phrase is one double-click away.

**A sidebar that shows where you are.** The category column now starts 20 px from the left edge — real breathing room for the first row — and a slim accent-coloured pill slides along that gutter into the row of the newly selected category, so the active category is obvious at a glance.

**Your phrases are just a file.** Everything lives in a plain, readable YAML file: back it up, edit it in any editor, keep it in Git or Dropbox, or hand it to a teammate. `--export` and `--import` make moving a phrase library between machines a one-liner.

**Move machines in one click.** The settings card has a **Data** tab with the import and export entry points. *Export migration package* bundles your phrase library **and** your application settings into a single `.fluxpkg` file; on the new machine, *Import migration package* puts everything back — hotkey, delivery mode, log level, language, start-with-Windows and the rest. *Export library* / *Import library* move the phrases alone and leave every setting untouched.

**Bilingual out of the box.** The interface ships in English and Simplified Chinese. It follows your Windows display language by default and can be pinned to either one in Settings.

**Native and small.** FluxPhrase is written in C++ against plain Win32 — no Electron, no bundled browser, no runtime to install. The only third-party component is [yaml-cpp](https://github.com/jbeder/yaml-cpp), which builds from source as part of the solution.

## A closer look

<p align="center">
  <img src="docs/screenshots/en-settings.png" width="380" alt="FluxPhrase settings card: injection mode, log level, hotkey, data directory, language, start-with-Windows toggle">
</p>

<p align="center">
  <img src="docs/screenshots/en-data.png" width="380" alt="FluxPhrase Data tab: export library, import library, export migration package, import migration package">
</p>

Everything lives in one small card with three tabs. **Settings** holds **Injection mode** (clipboard paste or type characters), **Log level**, **Hotkey**, **Data directory**, **Language** (*Follow system* / *Chinese (Simplified)* / *English*), and a **Start with Windows** toggle — on by default, it writes a per-user startup entry under `HKCU\...\Run`, so no admin rights are needed. The **Data** tab holds the import and export buttons. The **About** tab shows the version, a link to the [GitHub repository](https://github.com/kizemo/fluxphrase), and a **Check for updates** button. Update checks are manual only: clicking it asks [aiec.fun](https://www.aiec.fun/fluxphrase/) for the latest version, and if a newer release exists the button turns into **Update** — clicking it downloads the installer, verifies its SHA-256, and launches the silent installer (Windows shows an administrator confirmation with new steps). Nothing is checked automatically in the background.

## Install

### Download the installer

Get `FluxPhrase-1.6.2-setup.exe` from the [download page](https://www.aiec.fun/fluxphrase/) or the [**Releases page**](https://github.com/kizemo/fluxphrase/releases) and run it. The package is built with NSIS and registers an uninstaller in *Apps & features*. By default it installs to `D:\Program Files\FluxPhrase` when a fixed `D:` drive is present, otherwise to `Program Files` on the system drive; you can choose another folder during setup.

### Build from source

Requirements: Windows (x64) and Visual Studio 2022 or newer with the **Desktop development with C++** workload (MSVC x64 toolset + Windows SDK).

```powershell
git clone https://github.com/kizemo/fluxphrase.git
cd fluxphrase
.\tools\build-and-test.ps1
```

The script builds `Release|x64`, runs the unit test suite, and leaves the app at `build\Release\FluxPhrase.exe`. It exits non-zero if anything fails, so it works as a CI gate too. You can also open `flux-phrase.sln` in Visual Studio, choose **Release | x64**, and build.

To rebuild the installer yourself, install [NSIS](https://nsis.sourceforge.io/) and run `makensis installer\fluxphrase.nsi`.

## Using it

| Key / action | What happens |
| --- | --- |
| `Alt` + `.` | Show or hide the phrase panel (global, works over any app) |
| Type | Filter the phrase list |
| `↑` / `↓` | Move the selection |
| `Enter` | Send the selected phrase to the app you came from |
| Double-click a row | Same as `Enter` |
| `Esc` | Hide the panel |

Phrase management (new, edit, delete, reorder) and category management (new, rename, delete) are all in the panel's own toolbar and context menu, so you never have to leave the popup to keep your library tidy.

## Configuration

The data directory holds `config.yaml` and `phrases.yaml`. By default it is the folder containing `FluxPhrase.exe` when that folder is writable (handy for a portable copy on a USB stick), otherwise `%APPDATA%\FluxPhrase`. Logs always go to `%LOCALAPPDATA%\FluxPhrase\logs\fluxphrase.log`.

| Key in `config.yaml` | Meaning | Default |
| --- | --- | --- |
| `hotkey` | Global hotkey that toggles the panel | `Alt+.` |
| `inject_mode` | `clipboard` or `sendinput` | `clipboard` |
| `language` | `auto`, `zh-CN` or `en-US` | `auto` |
| `autostart` | Launch FluxPhrase when you sign in to Windows (per-user startup entry) | `true` |
| `log_level` | Verbosity written to the log file | — |
| `panel_x`, `panel_y` | Last panel position, so it reopens where you left it | — |
| `version` | Config schema version, rewritten by the app | — |

## Command line

```text
FluxPhrase.exe [--data-dir <dir>] [--import <file>] [--export <file>] [--help]
```

| Option | Purpose |
| --- | --- |
| `--data-dir <dir>` | Use a specific data directory instead of the default |
| `--import <file>` | Import phrases from a YAML file |
| `--export <file>` | Export your phrases to a YAML file |
| `--help` | Print usage |

`--import` and `--export` are mutually exclusive; passing both is rejected with exit code 2.

## Notes and limits

- **Windows only, x64 build.** The UI is hand-drawn Win32, so there is no cross-platform story here.
- **No account, no cloud, no telemetry endpoints.** Phrases are a local YAML file. If you want them on several machines, sync the file with whatever you already use.
- **Version 1.6.2** fixes the gap between the category label and the left edge of the blue selected capsule: the label now starts 10 px further inside the capsule (27 px instead of 7 px at 175% scaling). The sidebar gutter and the sliding indicator stay where 1.6.1 put them. No data format changes.
- **Version 1.6.1** fixes the two issues you reported: the count next to each category now refreshes the instant you add a phrase or move one to another category, and the category sidebar's left gutter grows again, from 20 px to 32 px, so the first row and its accent indicator no longer hug the window edge. No data format changes.
- **Version 1.6.0** adds a **Data** tab to the settings card with the import and export buttons, plus a one-click whole-machine migration package: your phrase library and your application settings are bundled into a single `.fluxpkg` file that restores on the new machine in one step. The category sidebar's left gutter is widened again, from 10 px to 20 px. No data format changes.
- **Version 1.5.0** polishes the category sidebar: the tree starts 8 px further from the left edge so the first row no longer sticks to the window border, and switching categories slides a slim accent-coloured indicator along the sidebar gutter into the row of the newly selected category. No data format changes.
- **Version 1.4.0** adds phrase library export and import: the right-click menu of the phrase list and the category tree can export the whole library to one file with every phrase's text, code, category, hierarchy, sort order and timestamps intact, and import a library back with a preview of what will be added or skipped — the merge never deletes existing data.
- **Version 1.3.0** adds a manual **Check for updates** button to the About tab: it reads `version.json` from aiec.fun, shows when a newer release is available, and its **Update** button downloads the installer, checks it against the manifest's SHA-256, and starts the silent installer. Updates are never checked automatically.
- **Version 1.2.4** lowers idle memory: closing the panel trims the working set, tray-only startup trims once, and the panel shadow buffer reuses its memory DC and DIB across frames.
- **Version 1.2.3** improves sorting and focus feedback: the selected row loses its highlight when focus moves to the category tree, drag sorting in the All phrases view now follows the drop position across categories, and category drags show an insert line.
- **Version 1.2.2** fixes the tray right-click menu, drops the system drop shadow that left a shadow band and allocated 4.2 MB on every panel show, and switches the app icon to the project logo. Its 24-hour working-set growth run came in at -12.494 MB.
- **Version 1.1.0** hardens text delivery with safer clipboard restoration, Unicode SendInput, elevation and remote-session handling, bilingual settings, and repeatable resource/stability measurement tools.
- **Version 1.0.0** was the first public release: phrase and category management, two delivery modes, hotkey, tray, CLI import/export, bilingual UI, a start-with-Windows toggle, an About tab, and an installer.

## License

[MIT](LICENSE) © 2026 Kizemo

<p align="center"><sub><a href="README.md">English</a> · <a href="README.zh-CN.md">简体中文</a></sub></p>