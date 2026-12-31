# FluxPhrase 1.6.2 交接文档（选中胶囊内文字左内距真正加宽）

- 文档路径：`docs/handoff-v1.6.2-tree-textpad-2026-12-31.md`
- 目标版本：**1.6.2**
- 发版提交：`c17368d25feed7323cd598396e6a68c658dcceed`（"FluxPhrase 1.6.2 with real left padding inside the selected category capsule"）
- 安装包：`release/FluxPhrase-1.6.2-setup.exe`，**518,670 B**，SHA-256 `39ed54390281e016419ecad6d940f5c544bf861cebf9ea895cf6fb586a1720ad`
- 下载页：`https://www.aiec.fun/fluxphrase/`（站点文件 + 1.6.2 安装包已上传并逐文件 md5+size 校验 OK，日志 `reports/release-v1.6.2-site-upload.txt`）
- 上一轮交接：`docs/handoff-v1.6.1-counts-inset-2026-12-31.md`（1.6.1 发版 + 计数刷新修复仍有效，本版未回退）

---

## 1. 背景与目标

用户重装 1.6.1 后带截图反馈：菜单里文本「全部短语」和蓝色胶囊的左边缘间距**仍然没有任何变化，还是过近**。

本轮目标：复盘为什么 1.5.0 / 1.6.0 / 1.6.1 连续三轮都没修到这个间距，并从根上修掉、发 1.6.2。

## 2. 复盘：为什么改了三轮都没变

1. 三轮改的都是 `src/manager/src/Layout.cpp` 的 `inset_l`（2→10→20→32 逻辑像素）——这是**挪动整棵 SysTreeView32 控件**。
2. 但「蓝色选中胶囊」是树控件 `TVS_FULLROWSELECT` 的原生整行高亮，从**树控件客户区左缘**起画；
   文字也是树控件自绘的，起点 = 控件客户区左缘 + 原生固定内距。整棵控件右移 ⇒ 胶囊和文字**一起右移**，二者之间的间距恒等于原生内距，
   用户看到的永远是同一个过近的间距。
3. 量化：用户截图（168dpi）胶囊左缘 x=58、文字白色笔画左缘 x=65 ⇒ 间距仅 **7px**；1.6.0/1.6.1 改完仍然是 7px。
4. 验收探针也量错了对象：`reports/probe-1.6.0-ui.ps1` 只断言 `TREE_LEFT_CLIENT=56 EXPECT_INSET=56`（控件左缘），
   从没量「文字到胶囊左缘」的相对间距，所以每轮都是 PASS，但用户的观感指标从未被测量。

## 3. 根因与修复

- 文件：`src/app/src/ManagerWindow.cpp` / `src/app/src/ManagerWindow.h`
  - 新增 `ManagerWindow::ApplyTreeTextPad()`：给 `tree_` 挂一张 **ILC_COLOR24|ILC_MASK 的全透明占位图列表**
    （宽 `Scale(10, dpi_)`、高 `Scale(16, dpi_)`，颜色位图任意 + 全白单色掩码=透明），
    在 `ApplyFont()` 末尾调用（创建时与 DPI 变化时重建；析构销毁）。
  - `RefreshTree()` / `AddCategories()` 的插入项统一带 `TVIF_IMAGE` + `iImage = 0`：原生树控件为带图项预留「图宽+间距」，
    文字整体右移；全行选中胶囊仍从控件左缘起画 ⇒ 胶囊左缘到文字之间的间距真正变大。
  - 踩过的坑：第一版用 `ILC_COLOR32` + 全零 DIB 想当透明图，结果占位图被画成**不透明黑块**（截图见历史中间态）；
    改用「颜色位图 + 全白单色掩码」后完全透明。
- 未改动：`Layout.cpp` 的 `inset_l=32`、滑动指示胶囊位置（`pill_x = tree.left - Scale(8)`）、缩进层级（`TVM_SETINDENT=14`）。

## 4. 已验证（可复现）

| 项 | 证据路径 | 结果 |
|---|---|---|
| 全量门禁 | `reports/release-v1.6.2-build.log` | phrase-core **158 tests, 0 failed**；text-sender **31 tests, 0 failed**；GATE_EXIT=0 |
| exe 版本资源 | `build/Release/FluxPhrase.exe` | FileVersion=**1.6.2**、ProductVersion=**1.6.2** |
| 间距实测（合成夹具，168dpi） | `reports/release-v1.6.2-treepad-probe.txt`（脚本 `reports/probe-1.6.2-tree-textpad.ps1`，抓帧 `reports/shots-1.6.2/textpad-crop.png`） | `CAPSULE_LEFT=56`、`TEXT_GLYPH_LEFT=83`、**GAP_TEXT_TO_CAPSULE=27px**（修复前 7px）；`INDICATOR_LEFT=42..48`、`INDICATOR_GAP_TO_CAPSULE=8` 不变；**RESULT=PASS** |
| 视觉复核 | `reports/shots-1.6.2/textpad-crop.png` | 蓝色选中胶囊内文字明显离开左缘；占位图透明、无黑块；未选中行缩进正常 |
| 安装包 | `reports/release-v1.6.2-makensis.log` | NSIS 退出码 0；518,670 B；SHA-256 `39ed5439…1720ad` |
| 站点 | `reports/release-v1.6.2-site-upload.txt` | version.json 指向 1.6.2，sha256 与安装包一致；全部文件远端 md5+size `OK` |

**探针纪律**：Default 桌面检查沿用既有脚本约定、被测窗口 `SetWindowPos(HWND_BOTTOM, SWP_NOACTIVATE)`、`PrintWindow(hwnd, hdc, 2)`、合成夹具 `reports/fixture-1.6.2-textpad-*`；不碰真机 phrases.yaml。

## 5. 推断与未验证（不得声称已验）

- **用户主观观感**：27px（168dpi，约 15 逻辑像素）内距是否「够呼吸」需用户装 1.6.2 确认；若还要更宽，把 `ApplyTreeTextPad()` 的 `Scale(10, dpi_)` 调大即可（每 1 逻辑像素 ≈ 1.75px@168dpi）。
- **实际安装**：本机未对用户正在使用的 `D:\Program Files\FluxPhrase` 做覆盖安装验证；装 1.6.2 时安装器会先结束运行中的进程（本轮跑门禁前手动停过一次旧进程 pid=132216 以释放单实例互斥体）。
- **嵌套分类挤压**：占位图宽同样作用于子分类行（叠加 indent 14），最深层的长分类名可能更早出现省略号，未逐一截图核对。
- 1.6.1 交接里的 UAC 弹窗、跨机迁移包演练、nginx 缓存头仍为留白，未在本轮处理。

## 6. 下阶段计划

1. 用户重装 1.6.2（核对安装包 SHA-256 `39ed5439…1720ad`）后反馈内距观感；若仍嫌近，调 `ApplyTreeTextPad` 的 `Scale(10, dpi_)`。
2. 深层嵌套分类长名称的省略号/计数可读性复核（可加一张多级分类夹具截图）。
3. 计数即时刷新的旁路写库路径核对（1.6.1 遗留第 2 项，未发现新缺陷）。
4. UAC 提权弹窗人工点验、跨机迁移包演练、站点 nginx 缓存头（需服务器权限）。

## 7. 本轮工具坑（下一棒直接避开）

1. **不要在 bash 工具里先 `cd` 再重定向写文件**：本地硬策略会以「工作目录变化后写目标无法安全校验」拦截；工作区已是仓库根，直接相对路径即可。
2. **源码文件带 UTF-8 BOM + 全 CRLF**：`edit` 工具会把整个文件改成 LF；本轮用 Python 以 `utf-8-sig` 读写 + `newline=''`，落盘后复核 `LF_ONLY=0`。
3. **`ILC_COLOR32` 全零位图在树控件里会画成不透明黑块**：透明占位必须用「颜色位图 + 全白单色掩码」。
4. **真机 FluxPhrase 运行时跑 `tools/build-and-test.ps1` 会红 2 条 tray 单实例用例**（`ERROR_ALREADY_EXISTS`）：先停掉运行中的实例（或按历史说明用 `FLUXPHRASE_INSTANCE_NAME`），本轮停掉 `D:\Program Files\FluxPhrase\FluxPhrase.exe` (pid 132216) 后 158+31 全绿。
5. **验收指标必须量用户在意的那条**：本轮探针先用「蓝色连续段长度 ≥80」找胶囊，被文字笔画打断后误判失败；改为「x≥50 的蓝色像素求 min/max + 胶囊列取样定上下 + 区域内白色像素最小 x」才稳定得到 `GAP=27`。
6. git push / fetch 经代理 TLS 失败：继续用 `reports/push-via-gh-api.py`（勿重写）。不读跨项目交接卡 `D:\Users\Duanyi\.minimax\maintenance\task-state\LATEST.md`。
