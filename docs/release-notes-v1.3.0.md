# FluxPhrase 1.3.0

## Manual update check on the About tab

- The About tab now has a **Check for updates** button. It is manual only; FluxPhrase never checks for updates on its own.
- Clicking it fetches `https://www.aiec.fun/fluxphrase/version.json`, compares the version with the running build, and reports either "Up to date" or the new version number.
- When a newer version exists, the button changes to **Update**. Clicking it downloads the installer from aiec.fun, verifies the file against the SHA-256 in the manifest, and launches the existing installer in silent mode. The app then exits so the installer can replace the program files.
- Download progress, verification failures, network errors and installer-launch failures are shown in the About tab in both Chinese and English.
- Windows will show an administrator confirmation because installing replaces files under Program Files.

## Install

Download `FluxPhrase-1.3.0-setup.exe`, run it and follow the installer. Upgrading keeps `config.yaml` and `phrases.yaml`. Uninstalling also keeps those user data files.
