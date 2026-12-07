# M5 性能预算优化 · 方案一第一棒 A（列表虚拟化）实施计划

> For agentic workers：本计划自包含。执行者无需回翻派工书或会话摘要即可动手。
> 所有「已验证 / 推断 / 未验证」边界、证据路径、工具坑均在本文与交接卡中写明。
> 命名规范见 `docs/fluxphrase-development-plan-v2.md` §12.1（文件名/目录名纯 ASCII，正文可中文，commit message 纯英文）。

## Goal（目标）

消除管理窗列表控件内 5000 条短语的逐行文本副本与逐行 `InsertItem` 开销，降低 `list_build_ms` 与搜索响应成本，为 M5 三项 FAIL（峰值 WS、热键、搜索）中的「搜索 ≤50ms@5000」与峰值 WS 提供产品侧改进。本棒只做 **A（列表虚拟化）**；B（预热）+ C（空闲回收）为第二棒，待 A 探针结果后另写计划。

**本棒交付边界（已获批）**：只交付代码改动 + 单元回归门禁（129 phrase-core / 31 text-sender，0 failed）。**不做运行时实测**（探针/热键/峰值 WS/空闲），因为 24h 长稳正在跑（runner 605540 / app 715260，热键单实例注册，双实例互相干扰），一切运行时验证须等长稳结束（预计 2026-12-08 ~22:05）。**不得声称性能达标**。

## Architecture（架构）

- 列表控件加 `LVS_OWNERDATA` 样式（虚拟列表）：控件不再存储每行文本/lParam，改为按需向父窗口取数。
- 父窗口 `WM_NOTIFY` 新增 `LVN_GETDISPINFOW` 分支：按行号从 `session_->visible()` 直查，供应 `LVIF_TEXT`（短语内容）与 `LVIF_PARAM`（短语 id，作控件内部 `NMLISTVIEW.lParam` 及未来调用的兜底）。
- `RefreshList` 不再 `DeleteAllItems` + 逐行 `InsertItem`，改为 `ListView_SetItemCountEx` 只更新行数；保留 `WM_SETREDRAW` 包裹、悬停清零、`InvalidateRect`、`[perf] list_build_ms` 日志键；补「清选中/焦点 + 回顶」以对齐旧 `DeleteAllItems` 语义。
- 所有原先经 `ListView_GetItem(LVIF_PARAM)` / `GetListItemId` 取 id 的生产路径，改为对 `session_->visible()` 越界检查后直取（确定性，不依赖 comctl32 对 `LVM_GETITEM` 是否触发 GETDISPINFO 的未验证行为）。涉及：`ActivatePhraseAt`、`SelectedPhraseId`、`SelectPhrase`、`ListSubclassProc` 编辑按钮、`OnListBeginDrag`、`OnDragMouseMove`。
- `DrawListItem` 取文本改为直查 `visible()`（本地 `wchar_t text[4096]` 拷贝），不再 `ListView_GetItemText`。
- `Session::visible()` 由按值返回改为 **const 引用返回**，消除每行直查的整表拷贝（~40KB/次）及 `RefreshStatus`/`RefreshEmptyState`/hits 每键击拷贝。
- **不建窗口侧缓存向量**（缓存有陈旧风险 ⇒ 上屏错短语）；直接骑 `session_->visible()`。
- `DragSort.h/cpp` 的 `GetListItemId` **完全不动**（保留为非生产路径函数）；树控件相关（`GetTreeItemId`、`OnTreeBeginDrag` 等）不动。

## Tech Stack（技术栈）

C++17 / Win32 comctl32 ListView（`LVS_OWNERDATA` + `LVS_OWNERDRAWFIXED` 共存）/ MSBuild（`flux-phrase.sln`，Release|x64）。无新增第三方依赖。

## Global Constraints（全局约束）

1. **禁碰长稳**：不杀 FluxPhrase.exe（用户进程 345840/347836、长稳 app 715260 / runner 605540 均不动）；构建用独立 OutDir `build-perf\`，**禁用 `tools/build-and-test.ps1`**（会重编长稳占用的 `build\Release`）。
2. **运行时验证推迟**：探针/热键/峰值/空闲实测须等 24h 长稳结束（~2026-12-08 22:05）。本棒只跑单元门禁。
3. **提交纪律**：禁 `git add -A`；显式 add 4 文件（`src/app/src/ManagerWindow.cpp`、`src/manager/include/fluxmanager/Session.h`、`src/manager/src/Session.cpp`、本计划）；commit subject+body 纯英文（提交前 `[regex]::Matches($msg,'[^\u0000-\u007F]')` 计数须 0）；分支 `m1-tray-config` 直推 `main`。
4. **handoff 不入库**；计划/方案/报告类 docs 入库。`.superpowers/`、`reports/`、`release/`、`build-v1.1.0/`、`build-perf/`、`docs/handoff-*.md` 保持 untracked。
5. **不动** release/、站点、版本号资源、`M5-report.md` 实测数字（FAIL 判定保持到探针复跑）。
6. 编辑保持文件原有 line endings；`Session.h`/`Session.cpp` 首行 UTF-8 BOM（局部 edit 不触及首行，BOM 保留）。
7. 峰值 WS ≤50MB 产品侧不确定可达（100 条已 57.61MB，GUI 固定成本主导）；A 或降数 MB 但大概率仍 >50，优化后仍 >50 需用户裁决改口径或接受 FAIL（属未来时点，本棒不问）。
8. 结论写进本项目 docs；不读跨项目交接卡（hook 注入的 `maintenance\task-state\LATEST.md` 属别的项目，不采信）。

## TDD 边界（如实披露）

- `Session::visible()` 改 const& 是**行为保持重构**：既有 `test/test_session.cpp` 对 `visible()` 的调用全为 `.size()`/`.empty()`/`[0]->content`/range-for（源码兼容已坐实），由 129 phrase-core 门禁覆盖、保持绿。按 TDD 的 REFACTOR 阶段处理（测试先在、改后保持绿）。
- ManagerWindow 虚拟化是**无单元 harness 的 Win32 UI 代码**：本棒不新增单元测试、不声称 UI 的 red-green 循环。其运行时正确性（搜索 ≤50ms@5000、列表渲染、拖拽/悬停/选中/双击上屏）由长稳结束后的探针四判据 + 7 自检 + 2 负控验证（第二棒前置）。这是已获批范围披露的边界，非静默跳过 TDD。
- `LVS_OWNERDATA` 与 `LVS_OWNERDRAWFIXED` 共存、虚拟列表选中/焦点态由控件维护：属**推断**，构建证编译、明日探针证运行时。

## Tasks（ bite-sized，含真实代码）

> 锚点原文已于本棒开工前盘上逐字重读坐实（ManagerWindow.cpp 全 2291 行、Session.h 54 行、Session.cpp 123 行）。下列 old→new 即编辑依据。

### Task 1：列表样式加 LVS_OWNERDATA（ManagerWindow.cpp:988）

old（30 空格缩进，锚唯一）：
```
                              LVS_OWNERDRAWFIXED | LVS_SHOWSELALWAYS | LVS_SINGLESEL,
```
new：
```
                              LVS_OWNERDATA | LVS_OWNERDRAWFIXED | LVS_SHOWSELALWAYS |
                              LVS_SINGLESEL,
```

### Task 2：WM_NOTIFY 插入 LVN_GETDISPINFOW 分支（ManagerWindow.cpp:736-738 之间）

old（6 空格缩进）：
```
      auto* hdr = reinterpret_cast<NMHDR*>(lp);
      if (hdr == nullptr) return 0;
      if (hdr->hwndFrom == tree_ && hdr->code == TVN_SELCHANGEDW) {
```
new：
```
      auto* hdr = reinterpret_cast<NMHDR*>(lp);
      if (hdr == nullptr) return 0;
      if (hdr->hwndFrom == list_ && hdr->code == LVN_GETDISPINFOW) {
        // M5 第一棒 A：LVS_OWNERDATA 虚拟列表——控件不存文本/lParam，按行号向 session_->visible() 取。
        auto* di = reinterpret_cast<NMLVDISPINFOW*>(lp);
        const int row = di->item.iItem;
        const phrasecore::Phrase* p = nullptr;
        if (session_ != nullptr && row >= 0) {
          const auto& rows = session_->visible();
          if (static_cast<size_t>(row) < rows.size()) p = rows[row];
        }
        if ((di->item.mask & LVIF_TEXT) != 0 && di->item.pszText != nullptr &&
            di->item.cchTextMax > 0) {
          const wchar_t* src = (p != nullptr) ? p->content.c_str() : L"";
          wcsncpy_s(di->item.pszText, di->item.cchTextMax, src, _TRUNCATE);
        }
        if ((di->item.mask & LVIF_PARAM) != 0) {
          di->item.lParam = (p != nullptr) ? static_cast<LPARAM>(p->id) : 0;
        }
        return 0;
      }
      if (hdr->hwndFrom == tree_ && hdr->code == TVN_SELCHANGEDW) {
```

### Task 3：RefreshList 改 SetItemCountEx（ManagerWindow.cpp:1384-1409）

old：整段 `void ManagerWindow::RefreshList() { ... }`（DeleteAllItems + 逐行 InsertItem 循环，含 `if (p == nullptr) continue;`）。
new：
```
void ManagerWindow::RefreshList() {
  if (list_ == nullptr || session_ == nullptr) return;
  // M5 计时日志（plan §8 归因）：列表重建是搜索响应与冷启动的主要成本。
  const ULONGLONG t_build = GetTickCount64();
  SendMessageW(list_, WM_SETREDRAW, FALSE, 0);
  // M5 第一棒 A：虚拟列表只更新行数，不再逐行 InsertItem、不在控件内复制文本。
  const auto& rows = session_->visible();
  const int count = static_cast<int>(rows.size());
  ListView_SetItemCountEx(list_, count, LVSICF_NOINVALIDATEALL);
  // 行号全部作废：悬停态一并清零，否则刷新后按钮会落在凑巧同号的行上。
  hover_row_ = -1;
  hover_edit_btn_ = false;
  // 对齐旧 DeleteAllItems 语义：清选中/焦点，回顶。
  ListView_SetItemState(list_, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
  if (count > 0) ListView_EnsureVisible(list_, 0, FALSE);
  SendMessageW(list_, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(list_, nullptr, TRUE);
  LogToApp(logging::Level::kInfo,
           Tr(L"[perf] list_build_ms=") + std::to_wstring(GetTickCount64() - t_build) +
               Tr(L" rows=") + std::to_wstring(count));
}
```

### Task 4：DrawListItem 取文本改直查（ManagerWindow.cpp:1184-1185）

old（2 空格缩进）：
```
  wchar_t text[4096];
  ListView_GetItemText(list_, static_cast<int>(dis->itemID), 0, text, 4096);
```
new（保留后续 1194 行 `const int row = ...` 供悬停按钮逻辑用；本块用局部 `r`，不冲突）：
```
  wchar_t text[4096];
  text[0] = L'\0';
  if (session_ != nullptr) {
    const auto& rows = session_->visible();
    const int r = static_cast<int>(dis->itemID);
    if (r >= 0 && static_cast<size_t>(r) < rows.size() && rows[r] != nullptr) {
      wcsncpy_s(text, rows[r]->content.c_str(), _TRUNCATE);
    }
  }
```
换行→空格循环、pad、hover 按钮自绘其余不动。

### Task 5：ActivatePhraseAt 直查（ManagerWindow.cpp:544-550）

old：
```
  if (row >= ListView_GetItemCount(list_)) return false;
  LVITEMW item{};
  item.mask = LVIF_PARAM;
  item.iItem = row;
  if (!ListView_GetItem(list_, &item)) return false;
  const int64_t id = static_cast<int64_t>(item.lParam);
  const phrasecore::Phrase* phrase = session_->library().FindPhrase(id);
```
new（保留前行 `session_==nullptr||list_==nullptr||row<0` 守卫与后续 null/content.empty 检查、状态栏文案、DeliverText）：
```
  const auto& rows = session_->visible();
  if (static_cast<size_t>(row) >= rows.size()) return false;
  const phrasecore::Phrase* phrase = rows[row];
```

### Task 6：SelectedPhraseId + SelectPhrase 直查（ManagerWindow.cpp:1551-1575，相邻一次编辑）

old：两函数全文（GetNextItem→GetItem(LVIF_PARAM)；SelectPhrase 逐行 GetItem 比对 id）。
new：
```
int64_t ManagerWindow::SelectedPhraseId() const {
  if (list_ == nullptr || session_ == nullptr) return 0;
  const int index = ListView_GetNextItem(list_, -1, LVNI_SELECTED);
  if (index < 0) return 0;
  const auto& rows = session_->visible();
  if (static_cast<size_t>(index) >= rows.size() || rows[index] == nullptr) return 0;
  return rows[index]->id;
}

void ManagerWindow::SelectPhrase(int64_t id) {
  if (list_ == nullptr || session_ == nullptr || id <= 0) return;
  const auto& rows = session_->visible();
  for (size_t i = 0; i < rows.size(); ++i) {
    if (rows[i] == nullptr || rows[i]->id != id) continue;
    ListView_SetItemState(list_, static_cast<int>(i), LVIS_SELECTED | LVIS_FOCUSED,
                          LVIS_SELECTED | LVIS_FOCUSED);
    ListView_EnsureVisible(list_, static_cast<int>(i), FALSE);
    return;
  }
}
```

### Task 7：ListSubclassProc 编辑按钮直查（ManagerWindow.cpp:1937-1943，8/10 空格缩进，盘上已核实）

old：
```
        LVITEMW item{};
        item.mask = LVIF_PARAM;
        item.iItem = row;
        if (ListView_GetItem(hwnd, &item) != FALSE) {
          self->SelectPhrase(static_cast<int64_t>(item.lParam));
          self->EditPhrase();
        }
```
new（静态成员函数可访问私有 session_；保留块尾 `return 0;`）：
```
        if (self->session_ != nullptr) {
          const auto& rows = self->session_->visible();
          if (row >= 0 && static_cast<size_t>(row) < rows.size() && rows[row] != nullptr) {
            self->SelectPhrase(rows[row]->id);
            self->EditPhrase();
          }
        }
```

### Task 8：OnListBeginDrag 直查（ManagerWindow.cpp:2101）

old（2 空格缩进）：
```
  const int64_t id = GetListItemId(list_, anchor);
```
new（保留后续 `id<=0` 拒绝路径与 FindPhrase null 检查）：
```
  int64_t id = 0;
  if (session_ != nullptr) {
    const auto& rows = session_->visible();
    if (anchor >= 0 && static_cast<size_t>(anchor) < rows.size() && rows[anchor] != nullptr) {
      id = rows[anchor]->id;
    }
  }
```

### Task 9：OnDragMouseMove 直查（ManagerWindow.cpp:2187-2188，4/8 空格缩进）

old：
```
    const int64_t hit_id =
        probe.hit_index >= 0 ? GetListItemId(list_, probe.hit_index) : 0;
```
new（保留后续 ResolveListDropTarget / 插入线逻辑）：
```
    int64_t hit_id = 0;
    if (session_ != nullptr && probe.hit_index >= 0) {
      const auto& rows = session_->visible();
      if (static_cast<size_t>(probe.hit_index) < rows.size() &&
          rows[probe.hit_index] != nullptr) {
        hit_id = rows[probe.hit_index]->id;
      }
    }
```

### Task 10：Session.h visible() 改 const&（Session.h:18）

old：
```
  std::vector<const phrasecore::Phrase*> visible() const;  // 当前可见短语（指针指向 library()）
```
new：
```
  const std::vector<const phrasecore::Phrase*>& visible() const;  // 当前可见短语（指针指向 library()）
```

### Task 11：Session.cpp visible() 改 const&（Session.cpp:20，单行函数）

old：
```
std::vector<const phrasecore::Phrase*> Session::visible() const { return visible_; }
```
new：
```
const std::vector<const phrasecore::Phrase*>& Session::visible() const { return visible_; }
```

## Verification（验证）

1. **隔离构建 + 单元门禁**（本棒唯一验证）：
   ```powershell
   $vsPath = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath
   & (Join-Path $vsPath 'MSBuild\Current\Bin\MSBuild.exe') flux-phrase.sln '/p:Configuration=Release' '/p:Platform=x64' '/p:OutDir=F:\soft\00selfmade\fluxphrase\build-perf\' /m /nologo /v:m
   "BUILD_EXIT=$LASTEXITCODE"
   & build-perf\phrase-core-tests.exe test\fixtures   # 期望 129 tests 0 failed
   & build-perf\text-sender-tests.exe                 # 期望 31 tests 0 failed
   ```
   构建证编译通过（含 OWNERDATA/OWNERDRAWFIXED 共存、wcsncpy_s、NMLVDISPINFOW）；门禁证 Session const& 与取数改动无回归。**不证运行时性能/正确性**。
2. **提交前 ASCII 自检**：`$msg=(git log -1 --format='%s%n%b') -join "`n"; ([regex]::Matches($msg,'[^\u0000-\u007F]')).Count` 须 0。
3. **运行时验证（推迟，第二棒前置）**：长稳结束后跑探针四判据 + 7 自检 + 2 负控，验搜索 ≤50ms@5000、列表渲染、拖拽/悬停/选中/双击上屏、峰值 WS、空闲 WS、热键。本棒不跑、不声称。

## Self-review（自审清单）

- [x] 11 处编辑锚点盘上逐字坐实（ListSubclassProc 缩进本棒开工时再核实为 8/10）。
- [x] 不建窗口侧缓存（避免陈旧上屏）；直查 visible()。
- [x] GetListItemId 生产路径全部改直查；DragSort 不动。
- [x] null/越界守卫保留（对齐旧 `if (p==nullptr) continue;` 防御）。
- [x] RefreshList 日志键 list_build_ms/rows 不变；清选中+回顶对齐旧语义。
- [x] Session const& 调用者源码兼容（只读）。
- [x] 全局约束：独立 OutDir、禁碰长稳、纯英文 commit、handoff 不入库、不动 release/站点/M5-report 数字。
- [x] TDD 边界如实披露（重构有既有覆盖；UI 无 harness、运行时推迟）。
- [x] 构建 + 129/31 门禁 0 failed（build-perf 隔离构建 BUILD_EXIT=0；phrase-core 129 tests 0 failed；text-sender 31 tests 0 failed；长稳 build\Release 未触碰）。
- [x] 提交推送流程含 HEAD/origin 回读一致、NON_ASCII=0 断言（纯英文 message；执行结果盘上回读值见 handoff-t31）。

## 第二棒（B+C）说明

B（预热）推高空闲 WS ⇒ 必须配套 C（空闲回收）保护空闲 ≤20MB 现有 PASS；C 回收软页错误可能推高热键 ⇒ 联测、热键优先。B+C 计划待 A 探针结果后另写，不在本棒范围。