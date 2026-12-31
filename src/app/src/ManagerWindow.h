#pragma once

// 管理器主窗口：工具栏 + 搜索 + 分类树 + 短语列表 + 空态 + 底栏（Cupertino 无边框卡片）。
// 窗口懒创建、关闭仅隐藏（常驻托盘）；Session 由 main 持有，窗口只借用。

#include <windows.h>

#include <commctrl.h>

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "fluxmanager/Layout.h"
#include "fluxmanager/Session.h"
#include "CardShadow.h"

namespace fluxphrase::app {

class ManagerWindow {
 public:
  ManagerWindow() = default;
  ~ManagerWindow();

  ManagerWindow(const ManagerWindow&) = delete;
  ManagerWindow& operator=(const ManagerWindow&) = delete;

  void SetSession(fluxmanager::Session* session) { session_ = session; }

  // config.yaml 的 inject_mode："clipboard"（默认）/ "sendinput"。
  void SetInjectMode(std::wstring mode) { inject_mode_ = std::move(mode); }

  // 逐字输入（sendinput）时每个字符的延时毫秒（0~100）。
  void SetSendInputDelay(int ms) { sendinput_delay_ms_ = ms; }

  // 注册窗口类（幂等）并按需创建窗口，随后显示到前台。失败返回 false 并写 *error。
  bool Show(HINSTANCE instance, std::wstring* error);

  // Alt+. 热键 / 托盘双击：可见且在前台 ⇒ 隐藏；否则 Show。
  bool ToggleVisible(HINSTANCE instance, std::wstring* error);

  void SetOnOpenSettings(std::function<void()> fn) { on_open_settings_ = std::move(fn); }

  // 底栏提示里的全局热键文案（设置卡里改键后即时更新）。
  void SetHotkeyText(std::wstring text) { hotkey_text_ = std::move(text); }

  // 界面语言切换后重建全部可见文案（窗口标题、搜索提示、空态、状态栏、树/列表、自绘按钮）。
  // 窗口未创建时是无害的空操作；菜单/气泡在弹出时现查 Tr()，无需在此处理。
  void ReloadTexts();

  HWND hwnd() const { return hwnd_; }
  int dpi() const { return dpi_; }

  // Alt+Up / Alt+Down（或 Ctrl+Shift+Up/Down）：delta = -1 上移、+1 下移。
  // 返回 true 表示消息已消费。public 只为让列表子类化过程能回调，不对外提供语义。
  bool OnSortHotkey(int delta);

  // ---- 导入 / 导出（短语库 + 整机迁移包，1.6.0）----
  // owner：文件对话框 / 确认框的父窗口。右键菜单路径传 hwnd_；
  //        设置卡「数据」页路径传设置卡句柄（否则文件对话框会开在设置卡后面）。
  void ExportLibrary(HWND owner);
  void ImportLibrary(HWND owner);

  // 把迁移包里的短语库字节合并进当前库（语义同「导入短语库」：空库 ⇒ 原样恢复，
  // 否则合并）。成功 true；失败 false 且 error 写入原因。
  // summary 非空时写入合并摘要（供调用方合并成一条提示）。
  // 本函数不弹框：确认框与结果提示由调用方统一做（整机迁移包流程）。
  bool ImportLibraryFromBytes(const std::string& library_bytes, std::wstring* summary,
                              std::wstring* error);

  // 短语库变动后刷新树 / 列表 / 空态 / 状态栏。
  void ReloadLibraryViews();

  // 整机迁移包（短语库 + 应用设置打包成一个文件，换机一键带走）。
  // 导出：保存对话框 → 打包 → 原子写盘（成功 / 失败提示都在内部弹窗）。
  void ExportMigrationPackage(HWND owner, const std::string& config_bytes);
  // 导入：打开对话框 → 返回所选文件路径；用户取消返回 false（不弹窗）。
  bool ImportMigrationPackage(HWND owner, std::wstring* path);

 private:
  // 分类切换滑动指示器的计时器 ID（父窗 WM_TIMER）。
  enum : UINT_PTR { kIndicatorTimerId = 0x1F1501 };

  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

  void CreateChildren(HWND hwnd);
  void ApplyFont();
  void ApplyTreeTextPad();
  // 搜索框：多行 EDIT 的排版矩形（EM_SETRECT）⇒ 文字垂直居中 + 左侧文字边距。
  void UpdateSearchTextMetrics();
  void Layout();
  void RebuildRegion();  // 圆角 region（WM_SIZE / DPI 变化后重建）
  void RefreshTree();
  void ComputeTreeCounts();   // 1.6.1：重算各分类短语计数（根 -1=总数、0=默认直属、各分类=直属）
  void RefreshTreeCounts();  // 1.6.1：只重算计数并重绘树，不重建树项（选中与滚动位置不动）
  void RefreshList();
  void RefreshStatus();
  void RefreshEmptyState();
  void OnSearchChanged();
  void OnTreeSelection(NMTREEVIEWW* tv);
  void NewPhrase();
  void EditPhrase();
  void DeletePhrase();
  void NewCategory();
  void RenameCategory();
  void DeleteCategory();
  void ShowAbout();
  int64_t SelectedPhraseId() const;
  void SelectPhrase(int64_t id);
  int SystemDpi() const;

  // 弹窗锚点：输入宿主（外部前台窗口）里输入框的光标位置；找不到返回 false。
  bool ComputeAnchorPoint(POINT* out) const;
  // 把窗口贴到锚点附近（放不下就翻到光标上方）；无锚点时回落工作区居中。
  void PlaceWindowNearAnchor(int w, int h);

  // ---- Cupertino 自绘（toolbar / 侧栏 / 底栏 / ownerdraw 行与按钮 / 树计数）----
  void PaintChrome(HWND hwnd, HDC dc);
  void DrawListItem(LPDRAWITEMSTRUCT dis);
  void DrawButton(LPDRAWITEMSTRUCT dis);
  // Task 20：悬停行右侧「编辑」按钮 —— 绘制、命中、点击路由共用这一份几何。
  RECT EditButtonRect(int row) const;
  void SetHoverRow(int row);
  LRESULT TreeCustomDraw(NMTVCUSTOMDRAW* cd);
  // 分类切换滑动指示器：侧栏左缘留白槽里的一颗强调色胶囊。
  // animate=true ⇒ 滑向新选中项（计时器驱动）；false ⇒ 直接落位（树重建/缩放/滚动后）。
  void UpdateIndicator(bool animate);
  void AnimateIndicator();
  RECT IndicatorGutterRect() const;
  void ShowListContextMenu(POINT screen_pt);
  void ShowTreeContextMenu(POINT screen_pt);

  // ---- 上屏（M4 前置；本轮按用户要求提前落地）----
  // 双击列表行 / 列表内 Enter：把短语内容注入宿主窗口，随后隐藏本窗口（= 自动关闭）。
  bool SendSelectedPhrase();
  bool ActivatePhraseAt(int row);
  bool DeliverText(const std::wstring& text);
  // 宿主 = 最近一次「不属于本进程」的前台窗口：经 WinEvent 钩子持续记录，
  // Show() 时再兜底记一次（用户点进本窗口后 GetForegroundWindow 只剩自己）。
  HWND ResolveHostWindow() const;
  static bool WaitForForeground(HWND host, int timeout_ms);
  // 注入前等宿主的「输入焦点」落回子控件（见 DeliverText 里的实测说明）。
  static bool WaitForInputFocus(HWND host, int timeout_ms);
  void NoteExternalForeground(HWND hwnd);
  static void CALLBACK OnForegroundEvent(HWINEVENTHOOK hook, DWORD event, HWND hwnd,
                                         LONG id_object, LONG id_child, DWORD thread, DWORD time);

  // 键盘导航：左 = 分类树，右 = 短语列表；回车 = 上屏，Esc = 关闭。
  void FocusTree();
  void FocusList();

  // ---- 排序（Task 6）----
  // 1104 / 1105：单分类视图 scope = 被移动短语自身 category_id 的全量成员（D-4）；
  // 「全部短语」视图 scope = 当前可见整张列表（即全库短语，搜索态禁止排序），整表平铺重排。
  // 顺序未变（已在边界）则零副作用：不写盘、不改选中。
  void MoveSelectedPhrase(int delta);
  std::vector<int64_t> ScopePhraseIds(int64_t category_id) const;
  std::vector<int64_t> ScopeCategoryIds(int64_t parent_id) const;
  bool IsSearchActive() const;
  void SetDragHint(const wchar_t* hint);

  // 新建短语时「＋ 新建分类…」的回调：先弹分类框，成功后回填下拉并选中新分类。
  // 函数指针 + void*（而非 std::function）让 PhraseDialog 不依赖 Session，分层不变。
  static bool CreateCategoryInlineThunk(void* context, HWND dialog, int64_t parent_id,
                                        int64_t* out_id);
  bool CreateCategoryInline(HWND dialog, int64_t parent_id, int64_t* out_id);

  // 拖拽入口：捕获设在主窗口 hwnd_，因此 WM_MOUSEMOVE / WM_LBUTTONUP 落在这里。
  void OnListBeginDrag(int i_item, POINT screen_pt);
  void OnTreeBeginDrag(NMHDR* hdr);
  void OnDragMouseMove();
  void OnDragButtonUp();
  void EndDragCapture();

  // Alt+Up/Down 的键盘消息落在有焦点的列表控件上，父窗口收不到，故子类化列表截获。
  static LRESULT CALLBACK ListSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  // 左右切换焦点要吃掉树自己的 VK_LEFT/VK_RIGHT 语义，故树也子类化。
  static LRESULT CALLBACK TreeSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  // 搜索框：Esc 收起窗口；WM_PAINT 后叠加放大镜图标。
  static LRESULT CALLBACK SearchSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  // 工具栏按钮：Esc 收起窗口（ownerdraw 按钮自身不处理键盘）。
  static LRESULT CALLBACK ButtonSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

  HWND hwnd_ = nullptr;
  HWND search_ = nullptr;
  HWND tree_ = nullptr;
  // 1.6.2：树项文字左侧内距的透明占位图列表（ApplyTreeTextPad 维护）。
  HIMAGELIST tree_pad_images_ = nullptr;
  int tree_pad_w_ = 0;
  int tree_pad_h_ = 0;
  HWND list_ = nullptr;
  HWND empty_ = nullptr;
  HWND status_ = nullptr;
  HWND settings_btn_ = nullptr;
  HWND new_btn_ = nullptr;
  HWND add_category_btn_ = nullptr;  // 侧栏「分类」头右侧的「+」：新建分类
  HFONT font_ = nullptr;
  HFONT list_text_font_ = nullptr;       // 14px 行正文
  HFONT meta_font_ = nullptr;            // 11px 计数/底栏
  HFONT button_font_ = nullptr;          // 13px semibold
  HFONT sidebar_header_font_ = nullptr;  // 11px semibold「分类」
  HFONT search_icon_font_ = nullptr;     // MDL2 14 放大镜
  HFONT gear_icon_font_ = nullptr;       // MDL2 16 齿轮
  HFONT plus_icon_font_ = nullptr;       // MDL2 12 加号
  HBRUSH bg_brush_ = nullptr;            // #F5F5F7
  HBRUSH search_bg_brush_ = nullptr;     // #E9E9EE
  int dpi_ = 96;
  // M5：窗口与搜索框 region 最近一次的几何。几何不变就跳过 SetWindowRgn（固定分配就地复用），
  // -1 = 从未设置过。见 ManagerWindow.cpp RebuildRegion()。
  int region_w_ = -1;
  int region_h_ = -1;
  int region_radius_ = -1;
  int search_region_w_ = -1;
  int search_region_h_ = -1;
  fluxshadow::Shadow shadow_;  // M3c Task 4: card drop shadow (layered shadow window)
  bool syncing_tree_ = false;
  // 树当前选中分类的镜像：-1 全部、0 默认、>0 真实分类（命令路由用）。
  int64_t current_category_id_ = -1;
  // 滑动指示器状态（父窗自绘，画在侧栏左缘留白槽里；indicator_y_ < 0 = 不显示）。
  int indicator_y_ = -1;         // 当前纵向位置（父窗客户区坐标）
  int indicator_target_y_ = -1;  // 目标纵向位置
  int indicator_h_ = 0;          // 胶囊高度（跟随选中行）
  UINT_PTR indicator_timer_ = 0; // 动画计时器句柄（0 = 未在跑）

  std::function<void()> on_open_settings_;
  fluxmanager::ManagerLayout layout_;   // 缓存供 paint/hittest
  std::map<int64_t, int> tree_counts_;  // 分类计数（RefreshTree 填）

  // 上屏簿记。
  std::wstring inject_mode_ = L"clipboard";
  int sendinput_delay_ms_ = 3;  // 逐字输入每字符延时（M4 速率控制）
  std::wstring hotkey_text_ = L"Alt+.";  // 底栏提示用的全局热键文案
  HWND host_window_ = nullptr;  // 最近一次外部前台窗口
  HWINEVENTHOOK fg_hook_ = nullptr;

  // 拖拽簿记：DragSort 纯函数负责决策，这里只保存「本次拖拽」的输入与状态。
  enum class DragKind { kNone, kList, kTree };
  DragKind drag_kind_ = DragKind::kNone;
  std::vector<int64_t> drag_scope_ids_;  // 拖拽起始时的 scope 全量顺序
  int64_t drag_item_id_ = 0;             // 被拖动项 id（短语 id 或分类 id）
  int64_t drag_scope_owner_ = 0;         // 列表 = 短语自身分类 id；树 = 父分类 id
  bool drag_all_phrases_ = false;        // 列表 = 「全部短语」视图：scope 为整表，提交走 ReorderAllPhrases
  int drag_from_index_ = -1;             // 被拖项在 scope 内的下标
  int drag_insert_index_ = -1;           // 落点（「移除前」口径），-1 = 无落点
  // 插入线锚定的可见行：混合视图的行下标与 scope 下标不同源，落点必须换算回行才能画线。
  int drag_mark_row_ = -1;               // -1 = 不画线
  bool drag_mark_after_ = false;         // true = 线画在 drag_mark_row_ 之下
  bool drag_inside_ = false;             // 光标是否在目标控件内（界外 = 取消）
  bool drag_same_scope_ = true;          // 命中项是否同 scope（跨父级 = 只提示不执行）
  bool drag_mark_shown_ = false;         // 插入线是否需要清除
  WNDPROC list_proc_ = nullptr;          // 列表原窗口过程（析构时还原）
  int hover_row_ = -1;                   // 鼠标悬停的列表行（-1 = 无）
  bool hover_edit_btn_ = false;          // 光标是否正落在该行「编辑」按钮上
  bool list_hover_track_ = false;        // 已登记 TME_LEAVE，无需重复登记
  WNDPROC tree_proc_ = nullptr;          // 树原窗口过程（析构时还原）
  WNDPROC search_proc_ = nullptr;        // 搜索框原窗口过程（析构时还原）
  WNDPROC button_proc_ = nullptr;        // 按钮原窗口过程（两按钮共用，析构时还原）

  fluxmanager::Session* session_ = nullptr;
};

}  // namespace fluxphrase::app
