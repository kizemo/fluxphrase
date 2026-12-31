# FluxPhrase 1.6.1 交接文档（分类计数即时刷新 + 侧栏左缘再放宽）

- 文档路径：`docs/handoff-v1.6.1-counts-inset-2026-12-31.md`
- 目标版本：**1.6.1**
- 发版提交：`6861e45c1213ea18a9b6760c73de7f0a7ee0a6ee`（"FluxPhrase 1.6.1 with instant category count refresh and a wider sidebar gutter"）
- 远端 `main` = 本地 `HEAD` = `6861e45c1213ea18a9b6760c73de7f0a7ee0a6ee`（`gh api` 重建同 SHA 快进，全程未 fetch）
- Release：`https://github.com/kizemo/fluxphrase/releases/tag/v1.6.1`（latest，非 draft）
- 安装包：`release/FluxPhrase-1.6.1-setup.exe`，**518,595 B**，SHA-256 `E17021D7311ED49948E5F385DBFADC4D9D4C0BC10080D44DAC98C95C67FC2DCA`
- 下载页：`https://www.aiec.fun/fluxphrase/`（安装包已上传，逐文件 md5+size 校验通过）

---

## 1. 背景与目标

1.6.0 发版后，用户重装安装包并实测，反馈两个问题：

1. **左侧边距"没有变化"**——「全部短语」文字与蓝色滑动指示胶囊的左边界仍然紧贴容器左侧，没有呼吸感。
2. **分类下的短语数量不实时更新**——新录入短语、或调整短语所属分类后，分类右侧的数字不立刻变化，经常保持错误数据一段时间才刷新。

本轮目标：定位并修掉这两个问题，作为 1.6.1 小修版本重新发版（用户需要新安装包才能拿到修复）。

## 2. 根因与修复

### 2.1 左侧边距（不是打包/安装问题）

- 先排除安装链问题：用户机器上 `D:\Program Files\FluxPhrase\FluxPhrase.exe` 的 SHA-256 与 `build\Release\FluxPhrase.exe`、安装包内解出的 exe **三者完全一致**（1,361,920 B，ver 1.6.0），注册表 `HKLM\Software\WOW6432Node\FluxPhrase` → InstallDir/Version 均为 1.6.0，进程确实从该路径运行。证据：`reports/bugfix-160-env-check.txt`。
- 再量化对比：1.6.0 胶囊左缘 **21px**、树文字左缘 ≈**40px**（168dpi）；1.5.0 胶囊左缘 ≈5px。⇒ 1.5.0→1.6.0 确实动过（inset_l 10→20 逻辑像素），但幅度太小，用户肉眼判为"没变化"。
- 修复：`src/manager/src/Layout.cpp` 的 `inset_l` 由 `Scale(20, dpi)` 改为 `Scale(32, dpi)`（并在注释里记录判断依据）。168dpi 实测：树左缘 35→**56px**、胶囊 21→**42px**、树文字 40→**60px**。指示胶囊仍紧贴选中行左侧，只加大与窗口边缘的距离。

### 2.2 分类计数不即时刷新

- 根因：`AddPhrase / UpdatePhrase / MovePhrase / DeletePhrase` 四条路径只刷新了右侧短语列表，**没有重算 `tree_counts_`**；而计数重算逻辑原本只存在于 `RefreshTree()`（整棵树重建）内部。所以任何不重建树的增删改之后，分类右侧数字都停在旧值，直到别的事件间接触发 `RefreshTree()`。
- 修复（`src/app/src/ManagerWindow.cpp` + `src/app/src/ManagerWindow.h`）：
  - 新增 `ComputeTreeCounts()`：把原 `RefreshTree()` 里的计数重算逻辑搬出来（根 = -1 记总数，0 记默认分类直属，各分类记直属数）。
  - 新增 `RefreshTreeCounts()`：`ComputeTreeCounts()` + `RedrawWindow(tree_, nullptr, nullptr, RDW_INVALIDATE|RDW_UPDATENOW|RDW_NOERASE)`——**只重绘不重建树项**，因此新增/编辑短语后树的选择、展开状态、滚动位置不跳动。
  - `RefreshTree()` 改为调用 `ComputeTreeCounts()`。
  - `NewPhrase()`（AddPhrase 后）、`EditPhrase()`（UpdatePhrase/MovePhrase 后）、`DeletePhrase()`（DeletePhrase 后）各补一行 `RefreshTreeCounts()`——**四条写路径全覆盖**（用户只报了新增/改分类，删除路径同样陈旧，一并修）。

### 2.3 版本号与文档

`src/manager/include/fluxmanager/Version.h`（kVersion）、`src/app/fluxphrase-app.rc`（FileVersion/ProductVersion）、`src/app/FluxPhrase.manifest`（assemblyIdentity）、`installer/fluxphrase.nsi`（8 处，含 OutFile 名、BrandingText、VIProductVersion、注册表 Version、卸载项 DisplayVersion）、`README.md` / `README.zh-CN.md`（版本徽章、安装包文件名、1.6.1 更新条目）、`site/fluxphrase/version.json`（由 `tools/update-site-manifest.ps1` 生成）。

## 3. 已验证（可复现）

| 项 | 证据路径 | 结果 |
|---|---|---|
| 全量门禁 | `reports/release-v1.6.1-build.log` | phrase-core **158 tests, 0 failed**；text-sender **31 tests, 0 failed**；GATE_EXIT=0 |
| 侧栏 inset 生效 | `reports/release-v1.6.1-ui-probe-run.txt`（脚本 `reports/probe-1.6.0-ui.ps1`） | `TREE_LEFT_CLIENT=56 EXPECT_INSET=56`；CHECKS_TOTAL=14 CHECKS_FAILED=0 **RESULT=PASS**（含设置页「数据」页导入导出按钮命中与整机迁移包端到端：导出 1,117 B、首行 `FLUXPHRASE-MIGRATION-1`；导入确认框「是(&Y)」后 `CFG_RESTORED=True`；accent `expLib=0 impLib=0 expPkg=17011 impPkg=17123`） |
| **计数即时刷新** | `reports/release-v1.6.1-counts-probe-run.txt`（脚本 `reports/probe-1.6.1-counts.ps1`） | 合成夹具实例，1200×950 窗口下真实 UI 新增一条短语：`PHRASES_BEFORE=5 → PHRASES_AFTER=6`；树列差分 `TREE_DIFF pixels=1008 bbox=x224 y124 w116 h158`；**CHECKS_TOTAL=2 CHECKS_FAILED=0 RESULT=PASS** |
| 计数数字肉眼核对 | `reports/shots-1.6.1/counts-before-crop.png` / `counts-after-crop.png` | 前：全部短语 **3** / 默认分类 **1** / 常用语 1 / 问候 1；后：全部短语 **4** / 默认分类 **2** / 常用语 1 / 问候 1，且新短语行出现 ⇒ **同一帧即刷新，无延迟** |
| 安装包 | `reports/release-v1.6.1-makensis.log` | makensis 退出码 0；518,595 B；SHA-256 `E17021D7311ED49948E5F385DBFADC4D9D4C0BC10080D44DAC98C95C67FC2DCA` |
| exe 版本资源 | `build/Release/FluxPhrase.exe` | FileVersion=**1.6.1**、ProductVersion=**1.6.1**（1.6.0 时这里是 1.6.0，本轮补齐 `.rc` 与 manifest） |
| 站点 | `site/fluxphrase/version.json` + `tools/upload-fluxphrase-site.py` | 已更新为 1.6.1 并上传，逐文件 md5+size 校验全部 OK；`https://www.aiec.fun/fluxphrase/` |
| 远端一致性 | `gh api repos/kizemo/fluxphrase/git/ref/heads/main` | remote = local = `6861e45c1213ea18a9b6760c73de7f0a7ee0a6ee` |

**探针纪律**：`reports/probe-1.6.1-counts.ps1` —— Default 桌面检查、被测窗口置底不激活（`SetWindowPos(HWND_BOTTOM, SWP_NOACTIVATE)`）、抓帧用 `PrintWindow(hwnd, hdc, 2)`、全程用**合成夹具** `reports/fixture-1.6.1-counts-*`（内容全部虚构）。**真机 phrases.yaml 零读取、零进代码、零进文档、零进截图**；本轮按决定**不对真机运行中的实例抓图、不跑探针**。

## 4. 推断与未验证（不得声称已验）

- **用户主观观感**：左缘从 20→32 逻辑像素是"明显加宽"，但"够不够呼吸"只能由用户重装 1.6.1 后确认。若仍嫌挤，下一步继续加宽（32→40 左右）。
- **UAC 弹窗**：本机 UAC 已禁用（`EnableLUA=0`），安装器的提权弹窗**未人工点验**，仍为留白。
- **nginx 缓存头**：站点 `Cache-Control: no-cache` 需服务器权限调整，未处理。
- **跨机迁移包人工演练**：自动化已覆盖单机往返，跨机换机场景仍需人工确认。
- **真机数据迁移**：1.6.1 未做任何数据格式变更，用户数据兼容；但**未在真机实例上做导入/迁移演练**。

## 5. 下阶段计划

1. 用户重装 1.6.1 并反馈：左侧留白观感 + 计数是否即时刷新（若仍陈旧，先查是否装到了旧包，SHA-256 比对 `E17021D7…D2DCA`）。
2. 若计数仍有残留场景，扩展 `RefreshTreeCounts()` 的调用点（当前只覆盖 增/改/删 三条入口，需核对是否有后台导入/排序等旁路写库路径）。
3. UAC 提权弹窗人工点验（需一台开着 UAC 的机器）。
4. 跨机迁移包演练（旧机导出→新机导入→比对短语库与设置）。
5. 站点 nginx 缓存头调整（需服务器权限）。

## 6. 本轮工具坑（下一棒直接避开）

1. **`edit` 工具会把整个文件写成 LF 换行**，而本仓库工作树是 CRLF（`core.autocrlf=true`，无 `.gitattributes`）。改完必须字节级还原并复核 `git diff --stat` 无换行噪声（本轮 `Layout.cpp` 已踩过一次，CRLF=143 / LF_ONLY=0 为正确态）。
2. **PowerShell 嵌套数组字面量会被展开成位置参数**：`f @(@('a','b'))` 会把内层数组摊平成两个参数。本轮因此把 `FluxPhrase.manifest` 误替换 6 处 `v`→`e`（好在异常在写盘前抛出，文件未被污染）。批量替换请用扁平 `[string[]]` 成对传参，或写成独立 `.ps1` 再执行。
3. **分类树是管理器窗口自绘的**：`SysTreeView32` 子控件只有 110px 宽（辅助控件），对它抓帧永远看不到计数列。要抓**管理器窗口本体**再裁左侧树列区域（x 0–340、y 0–320）。
4. **树列太窄时不绘制计数**：窗口窄到树列 ≲200px 时数字根本不画（这也是用户"数字很久才出现"的一部分观感来源）。差分取证必须把窗口放大到 ≥1200px 宽再对比。
5. **跨进程读控件文本不能用 `GetWindowText`**（跨进程返回空串），要用 `SendMessage` + `WM_GETTEXT`（`StringBuilder` 缓冲）；写文本用 `WM_SETTEXT` 可行。
6. **新建短语按钮没有窗口文本**（自定义绘制），UIA 按名字找不到、BM_CLICK 按文本也找不到；必须 `PostMessageW(mgr, WM_COMMAND, 1101, 0)`（用 SendMessage 会因模态弹窗阻塞而死锁）。短语弹窗内容框是标准 EDIT，id **3001**；确定按钮 = `GetDlgItem(dlg, 1)` + `BM_CLICK`。
7. **函数形参不能叫 `$pid`**（内置只读变量）；`Get-Process` 的 `.Path` 对无权限进程会抛异常，须 try/catch。
8. **`Remove-Item` 被硬策略拦截**（删除走 `mavis-trash`）：脚本要"清目录"时改用唯一时间戳目录名，不要删。
9. **git push / git fetch 经本地代理 TLS 握手失败**：必须用 `reports/push-via-gh-api.py`（blob → tree → commit 重建同 SHA，再 `PATCH /git/refs/heads/main` 快进）。**勿重写该脚本**。
10. **不读跨项目交接卡**：`D:\Users\Duanyi\.minimax\maintenance\task-state\LATEST.md` 属别的项目（FluxLog/ecclaw 的卡），结论只写进本仓库 `docs/`。
