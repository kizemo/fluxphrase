# FluxPhrase 1.2.3

## Selection and drag sorting

- The selected phrase row no longer keeps its highlight when keyboard focus moves to the category tree. The highlight returns when focus comes back to the list, and the selection is preserved.
- Drag sorting in the "All phrases" view now reorders the whole visible list: dropping a phrase on or between rows of other categories places it exactly at the drop position. The single-category view still reorders within that category.
- Dragging a category in the category tree now shows an accent-colored insert line at the drop position, and the drag attaches to the node being dragged instead of the previously selected node.
- Dropping on a row of another category, or on the empty area below the last row, is no longer ignored: the insertion point snaps to the nearest valid slot.
- Sorting stays blocked while a search is active, with a visible status hint.

## Verification

- Release build gate: 134 phrase-core tests and 31 text-sender tests, all passing. Five new tests cover whole-list phrase reordering and its search-state guard. The two tray single-instance cases need the production mutex name free; run them with `FLUXPHRASE_INSTANCE_NAME` set to a scratch name when an installed copy is running.
- UI probes on the release build verified the focus highlight toggle and four drag scenarios: single-category reorder, whole-list tail drop, whole-list cross-category drop, and category tree drag.
- Installer size 473,900 bytes and portable exe size 1,223,680 bytes are both inside the plan budgets.

## Known limits

- The panel peak working set budget of 50 MB is still open: 60.664 MB in the 24-hour run and 62.89 MB on the 5,000-phrase probe. Work on it is deferred by decision, not abandoned.
- The first hotkey press that creates the panel is not counted against the 200 ms hotkey budget; the budget applies to steady-state reuse.
- Shadow residue could not be captured with screenshots on the build machine because the capture path is blind to compositor-drawn shadows. Window-state probes show the shadow windows are gone.
- WeChat, QQ, TIM, Windows Terminal itself, elevated windows, Remote Desktop and raw-input games still require manual verification.
- The installer is unsigned, so SmartScreen may warn on first run.

## Install

Download `FluxPhrase-1.2.3-setup.exe`, run it and follow the installer. Upgrading keeps `config.yaml` and `phrases.yaml`. Uninstalling also keeps those user data files.
