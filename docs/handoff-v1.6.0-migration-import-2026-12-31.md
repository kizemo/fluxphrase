# FluxPhrase 1.6.0 交接文档（设置页导入/导出 + 一键整机迁移 + 侧栏留白加宽）

- 文档路径：`docs/handoff-v1.6.0-migration-import-2026-12-31.md`
- 目标版本：**1.6.0**
- 上一棒：1.5.0（侧栏留白 + 滑动指示器），收口文档 `docs/release-notes-v1.5.0.md` 与 1.5.0 交接条目已入库。

---

## 1. 背景与目标（用户原话要点）

2026-12-31 用户对 1.5.0 的反馈与指令：

1. **导入导出功能没有实现，或者没有在 UI 中提供入口。** 要求：**在设置页面增加「导入、导出」按键，并确保功能真正实现**；并明确**接受「一键整机迁移」建议**（把短语库 + 设置打包带走，换机一键恢复）。
2. **如附图，全部短语距离容器左侧仍然距离过小，没有呼吸感。** 要求：**增加距离**。

本轮目标版本 1.6.0，两件事同时落地：补齐设置页的数据入口并把导入导出真正跑通（外加整机迁移包），同时继续加大侧栏左侧留白。

---

## 2. 本轮交付（改了什么、为什么这么改）

### 2.1 设置卡新增第三个页签「数据」

- 设置卡由 **2 页签变 3 页签**：`设置 / 数据 / 关于`（内部 `page` 语义 0=设置 / 1=数据 / 2=关于）。
- 裁决理由：设置卡是 420×504 逻辑尺寸的自绘卡片，往「设置」页里塞四个按钮会纵向溢出；新开一页最省事也最稳。
- 数据页四个按钮（整页自绘 `DrawDataButton`，与「关于」页同构）：

  | 按钮 | 角色 | 命中区（逻辑坐标） |
  |---|---|---|
  | 导出短语库 | 次按钮（白底描边） | x 24..200, y 92..128 |
  | 导入短语库 | 次按钮（白底描边） | x 220..396, y 92..128 |
  | 导出整机迁移包 | 主按钮（accent 实心） | x 24..200, y 140..176 |
  | 导入整机迁移包 | 主按钮（accent 实心） | x 220..396, y 140..176 |

- 页眉三标签命中区：x 16..76 / 86..146 / 156..216，y 0..46。
- 涉及文件：`src/app/src/SettingsDialog.h`、`src/app/src/SettingsDialog.cpp`、`src/app/src/main.cpp`。

### 2.2 一键整机迁移（新增 `fluxmanager::Migration`）

- 新增 `src/manager/include/fluxmanager/Migration.h`、`src/manager/src/Migration.cpp`（自写 base64，**不引入 yaml-cpp 等新依赖**）。
- 迁移包格式（纯文本 + base64，保证字节级可还原、无编码坑、便于单测）：

  ```
  FLUXPHRASE-MIGRATION-1
  app: 1.6.0
  library: <base64>
  config: <base64>
  ```

- 导入语义（裁决）：
  - **短语库走合并**，不删现有数据（复用既有 `fluxmanager::PreviewLibraryImport` / `Session::ImportLibrary`）。
  - **设置写回 `config.yaml`**，写之前先 `BackupFile` 备份成 `config.yaml.bak-<时间戳>`；配置以原始字节进包，导入后用 `LoadConfig` 重载。
  - 语言 / 开机启动 / 上屏方式 / 日志级别**立即生效**；热键若与别的程序冲突，则**保持旧热键并把磁盘配置改回旧值**。
  - 确认框只做**一次**：「确认导入整机迁移包 / 迁移包将覆盖当前设置」（`MB_YESNO`）。
  - 设置卡里 combo/热键/开关在导入后刷成新值并清掉 `hotkey_dirty`（否则用户随后点「保存」会用旧字段覆盖刚恢复的配置）→ `DataActionContext{refreshed_changed, refreshed}` + `ApplyRefreshedConfig`。
- 分工：`ManagerWindow` 负责短语库导入导出、迁移包的保存/打开对话框与打包落盘；`main.cpp` 负责迁移包读取解析、设置恢复与立即生效。

### 2.3 侧栏留白继续加宽

- `src/manager/src/Layout.cpp`：`inset_l` 由 `Scale(10, dpi)` 改为 **`Scale(20, dpi)`**。
- `src/app/src/ManagerWindow.cpp`（PaintChrome）：滑动指示胶囊的 x 由 `layout_.sidebar.left + 3px` 改为 **紧贴 `layout_.tree.left - 8px`**（下限 `sidebar.left + 2px`），这样「更宽的留白」不会把滑块孤立在窗口边缘。
- 实测结果：侧栏树控件左边缘在客户端坐标 **35px**（168dpi 下期望 35px，= 20 逻辑px），见 §3 探针证据。

---

## 3. 已验证（证据全部在盘上，可回读）

| 项 | 证据 | 结果 |
|---|---|---|
| 全量门禁 | `reports/release-v1.6.0-build.log` | phrase-core **158 tests, 0 failed**；text-sender **31 tests, 0 failed**；GATE_EXIT=0 |
| 迁移包单测 | `test/test_migration.cpp`（10 例，自动纳入 `test/phrase-core-tests.vcxproj`） | base64 往返 / 非法输入、包往返保字节、无 config 往返、拒外来文件、拒损坏载荷、导出可解析文件、导出备份保留旧字节、导出失败保留旧字节、拒缺失文件 |
| 安装包 | `release/FluxPhrase-1.6.0-setup.exe` | **518,364 B**，SHA-256 `51A95E45EC0642BAADF0475BC36AE92812DEA12286481AC8ED2CB99712B19DE7`；日志 `reports/release-v1.6.0-makensis.log` |
| 主程序 | `build/Release/FluxPhrase.exe` | **1,361,920 B**，SHA-256 `6EFB666FA02B96DC5648EDCFCED087929D298EA45C3C71867E6C6FB3CE7FF204` |
| 数据页按钮渲染 | `reports/release-v1.6.0-ui-probe.txt` | accent 像素计数 `expLib=0 impLib=0 expPkg=17011 impPkg=17123` ⇒ 两个主按钮填充强调色、两个次按钮无强调色；三页签切换生效 |
| 侧栏留白 | 同上 | `TREE_LEFT_CLIENT=35 EXPECT_INSET=35`（168dpi） |
| 界面截图 | `docs/screenshots/zh-main.png`、`zh-settings.png`、`zh-data.png`、`en-main.png`、`en-settings.png`、`en-data.png` | 中文 1155×945 / 735×882；英文同款 |
| 站点 | `site/fluxphrase/version.json` + `tools/upload-fluxphrase-site.py` | 已更新为 1.6.0 并上传，逐文件 md5+size 校验通过（`https://www.aiec.fun/fluxphrase/`） |
| **导出端到端（UI 实测）** | `reports/release-v1.6.0-ui-probe.txt`（第 10 跑） | 点「导出整机迁移包」→ 系统保存对话框 → 真实产出 `FluxPhrase-backup-<时间戳>.fluxpkg`，**1,117 B**，首行 `FLUXPHRASE-MIGRATION-1` |
| **导入端到端（UI 实测）** | 同上 | UIA 在文件列表选中该包 → 应用弹出「确认导入整机迁移包 / Import the full backup?」→ 点「是」→ **配置被还原**（`CFG_RESTORED=True`，原热键 `Alt+.` 回来）+ **生成备份** `config.yaml.bak-*`（`CONFIG_BACKUP_COUNT=1`） |
| 探针总结 | 同上 | `CHECKS_TOTAL=14 CHECKS_FAILED=0` → `RESULT=PASS`（中/英各一轮，14 项全绿） |

**探针纪律**：`reports/probe-1.6.0-ui.ps1` —— Default 桌面检查、被测窗口置底不激活、抓帧用 `PrintWindow(hwnd, hdc, 2)`、全程用**合成夹具** `reports/fixture-1.6.0-ui`（内容全部虚构），**真机 phrases.yaml 零读取、零进代码、零进文档、零进截图**。

---

## 4. 未验证 / 留白（不要当成已通过）

- **服务器 nginx `Cache-Control: no-cache`**：需服务器权限，本轮未改。
- **UAC 弹窗人工点验**：本机 `EnableLUA=0`，无法点验，禁止声称已验。
- **导入端的跨机人工演练**：自动化探针已把「点确认 → 配置被还原 → 生成备份」三步跑通（见 §3），但那是脚本代点、单机往返；**换机真实演练**（旧机导出 → 新机导入 → 比对短语与设置）仍建议人工做一次，见 §5。

---

## 5. 下一步建议

1. **换机演练（最优先）**：旧机器导出整机迁移包 → 新机器导入 → 比对短语库与设置是否一致（这是 1.6.0 的核心卖点；自动化已覆盖单机往返，跨机场景仍需人工确认）。
2. 人工点验一次导入迁移包（可选）：设置 → 数据 → 导入整机迁移包 → 选一个 `.fluxpkg` → 确认覆盖 → 看提示「短语库与设置已恢复」，并检查 `config.yaml.bak-*` 备份是否生成。
3. 服务器侧把站点缓存头补上 `Cache-Control: no-cache`，避免旧安装包被缓存住。
4. 后续可考虑：迁移包加密（目前是明文 base64，只是不含密钥）、导入时给出「合并/替换」选项。

---

## 6. 本轮踩过的工具坑（别重试）

1. **跨进程 `SendMessageW` 发 `WM_LBUTTONDOWN` 会死锁**：目标线程在处理里弹模态对话框（`GetSaveFileNameW`）⇒ 调用方永久阻塞。探针里所有 `WM_LBUTTONDOWN` 一律用 `PostMessageW`。
2. **系统「保存」对话框**：刚弹出时文件名框还是**独立的 `Edit id=1001`**（稍后才被塞进 `ComboBoxEx32`），此刻 `WM_SETTEXT` 有效；这时写进去的路径会被对话框正确采用。
3. **系统「打开」对话框是现代壳层**：结构为 `DUIViewWndClassName` / `DirectUIHWND` / `SHELLDLL_DefView(id=1121)`，文件名框是 `ComboBoxEx32(1148) → ComboBox(1148) → Edit(1148)`；`WM_SETTEXT` 后壳层不认（它只认「真输入事件」），**UIA 也只暴露搜索框**（`AutomationId=SearchEditBox`），暴露不到文件名框。非前台进程无法用键盘注入 → 导入端自动化到此为止。
4. **同一文件的多个 `edit` 调用不能并行**（会互相覆盖丢改动）。
5. **PowerShell 数组字面量** `@(Scale 24 $dpi, Scale 92 $dpi)` 会被解析成「一次调用传数组」而报错 ⇒ 必须写成 `@((Scale 24 $dpi), (Scale 92 $dpi), ...)`。
6. **`bash` 工具就是 pwsh**；字符串里嵌套单引号极易被改坏 ⇒ 改文件优先用 `write`/`edit` 或 `reports/patch-*.ps1`（每处替换断言「恰好命中一次」）。
7. **门禁必须带临时实例名**：本机装过 1.5.0 会占着生产互斥量名，托盘 2 个单实例用例会假失败 ⇒ `$env:FLUXPHRASE_INSTANCE_NAME='FluxPhrase-Gate-160'`（`src/app/src/Tray.cpp` 支持该环境变量）。
8. **git push/fetch 经本地代理 TLS 握手失败** ⇒ 用 `reports/push-via-gh-api.py` 重建**同一个** commit 对象（blob → tree → commit，作者/提交者/日期/message 逐字段照抄，message 试 3 个变体直到 SHA 与本地完全一致）→ `PATCH /git/refs/heads/main` 快进；全程无需 fetch。
9. **钩子给的 `maintenance\task-state\LATEST.md` 属别的项目，不读**；结论只写进本仓库 `docs/`。
10. `gh release view --jq` 不支持 `isLatest` 字段。
11. **本机 MessageBox 的按钮 ctrl id 不是标准值**：实测「确定」= **2**、「是(&Y)」= 6、「否(&N)」= 7 ⇒ 按 id=1 点「确定」会点空。探针的 `Click-Button` 已改成「先按 id 找、找不到再按**按钮文本**兜底」（`确定|OK` / `是|Yes`）。
12. **残留的模态消息框会卡死主线程**：上一段流程的「导出完成」提示若没被关掉，应用主线程停在 `MessageBoxW` 里，之后 `PostMessageW` 点的按钮根本不会被处理 ⇒ 表现为「点了没反应」。探针现在每段流程前先清残留消息框。
13. **现代壳层忽略后台注入的文件名，但 UIA 选列表项有效**：`WM_SETTEXT` / `WM_CHAR` 写进文件名框后回读正确，壳层内部却不采纳（导出仍用默认文件名）；而 **UIA `SelectionItemPattern.Select()` 选中列表里的 `.fluxpkg` 项**会被壳层真正采纳（打开/保存按钮随即解禁）。⇒ 自动化选文件必须走 UIA 列表项，且要等列表项出现（刚弹窗时 `UIA_LISTITEM_COUNT=0`，稍后才有）。
