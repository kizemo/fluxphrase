#pragma once
// 极简国际化：header-only，中文原文即 key。
//
// 设计取舍：
//   * 中文模式下 Tr() 直接返回入参指针（零拷贝、零分配），英文模式查静态表；
//   * 表未命中一律回落原文，永不返回空指针 ⇒ 漏翻只会露出中文，不会崩溃或空白；
//   * 语言状态放在 inline 函数内局部静态，全程序唯一，且不产生任何链接依赖，
//     tray / manager / app 三个静态库与 exe 共享同一份状态。
#include <windows.h>
#include <cwchar>
#include <cwctype>
#include <string>

namespace fluxphrase::i18n {

// 界面语言。kZhCN 同时充当"未配置"的回落值。
enum class Language { kZhCN = 0, kEnUS = 1 };

// 系统首选语言是否为中文（按主语言 ID 判断，繁体中文同样命中）。
inline bool SystemPrefersChinese() {
  const LANGID lang = GetUserDefaultUILanguage();
  return PRIMARYLANGID(lang) == LANG_CHINESE;
}

inline Language SystemPreferredLanguage() {
  return SystemPrefersChinese() ? Language::kZhCN : Language::kEnUS;
}

// 全程序唯一的语言状态。
inline Language& CurrentLanguageRef() {
  static Language lang = SystemPreferredLanguage();
  return lang;
}

inline Language GetLanguage() { return CurrentLanguageRef(); }

inline void SetLanguage(Language lang) { CurrentLanguageRef() = lang; }

// 写入 config.yaml 的取值。
inline const wchar_t* LanguageTag(Language lang) {
  return lang == Language::kEnUS ? L"en-US" : L"zh-CN";
}

// 解析 config.yaml 取值：zh* / en* 前缀、大小写不敏感；其余 ok=false 且回落系统语言。
inline Language ParseLanguageTag(const std::wstring& text, bool* ok) {
  std::wstring lower;
  lower.reserve(text.size());
  for (wchar_t c : text) {
    lower.push_back(static_cast<wchar_t>(towlower(static_cast<wint_t>(c))));
  }
  if (lower.rfind(L"zh", 0) == 0) {
    if (ok != nullptr) *ok = true;
    return Language::kZhCN;
  }
  if (lower.rfind(L"en", 0) == 0) {
    if (ok != nullptr) *ok = true;
    return Language::kEnUS;
  }
  if (ok != nullptr) *ok = false;
  return SystemPreferredLanguage();
}

struct Entry {
  const wchar_t* zh;
  const wchar_t* en;
};

// 中文 → 英文对照表。key 必须与源码字面量逐字节一致（含标点与尾随空格）。
inline const wchar_t* Tr(const wchar_t* zh) {
  if (zh == nullptr) return L"";
  if (CurrentLanguageRef() == Language::kZhCN) return zh;

  static const Entry kTable[] = {
      // ---- tray ----
      {L"（错误码 ", L" (error code "},
      {L"创建单实例互斥体失败", L"Failed to create the single-instance mutex"},
      {L"已有实例在运行：命名互斥体已存在（ERROR_ALREADY_EXISTS）",
       L"An instance is already running: the named mutex exists (ERROR_ALREADY_EXISTS)"},
      {L"生成托盘图标失败", L"Failed to create the tray icon"},
      {L"注册托盘图标失败（Shell_NotifyIcon NIM_ADD）",
       L"Failed to register the tray icon (Shell_NotifyIcon NIM_ADD)"},
      {L"管理编辑器", L"Open Manager"},
      {L"显示界面", L"Show Window"},
      {L"设置", L"Settings"},
      {L"退出", L"Exit"},

      // ---- manager 库层 ----
      {L"短语内容不能为空。", L"Phrase content cannot be empty."},
      {L"编码不能包含换行。", L"The key cannot contain line breaks."},
      {L"分类名称不能为空。", L"Category name cannot be empty."},
      {L"搜索状态下不能排序", L"Cannot reorder while searching"},

      // ---- 分类对话框 ----
      {L"（顶级）", L"(top level)"},
      {L"同一父级下已存在名为「", L"A category named “"},
      {L"」的分类。仍要保存吗？", L"” already exists under the same parent. Save anyway?"},
      {L"分类名称重复", L"Duplicate category name"},
      {L"名称与同级分类重复", L"The name duplicates a sibling category"},
      {L"名称", L"Name"},
      {L"父级分类", L"Parent category"},
      {L"保存", L"Save"},
      {L"取消", L"Cancel"},
      {L"重命名分类", L"Rename Category"},
      {L"新建分类", L"New Category"},

      // ---- 管理器窗口 ----
      {L"请用『编辑分类』修改上级", L"Use “Edit Category” to change the parent"},
      {L"已取消拖拽排序", L"Drag sorting cancelled"},
      {L"实例句柄为空", L"Instance handle is null"},
      {L"管理器窗口类注册失败", L"Failed to register the manager window class"},
      {L"FluxPhrase 短语管理器", L"FluxPhrase Phrase Manager"},
      {L"管理器窗口创建失败", L"Failed to create the manager window"},
      {L"上屏失败：没有记录到宿主窗口，请先点一下要输入的输入框再打开 FluxPhrase",
       L"Inject failed: no host window recorded. Click the target input box first, then open "
       L"FluxPhrase."},
      {L"上屏失败：没能把焦点交还给原窗口",
       L"Inject failed: could not return focus to the original window"},
      {L"上屏失败：焦点已切到其他窗口，已取消",
       L"Inject failed: focus moved to another window; cancelled"},
      {L"上屏失败：隐藏后焦点未能交还给原窗口",
       L"Inject failed: focus was not returned to the original window after hiding"},
      {L"上屏失败：无法写入宿主窗口", L"Inject failed: could not write to the host window"},
      {L"这条短语没有可以上屏的内容", L"This phrase has no content to inject"},
      {L"搜索短语", L"Search phrases"},
      {L"短语", L"Phrase"},
      {L"暂无短语：点右上角『新建』添加，或用右键菜单导入。",
       L"No phrases yet. Click “New” at the top right, or use the context menu to import."},
      {L"分类", L"Category"},
      {L"↑↓ 选择 · Enter 上屏 · Esc 收起 · ", L"↑↓ select · Enter inject · Esc hide · "},
      {L" 唤起/隐藏", L" show/hide"},
      {L"编辑", L"Edit"},
      {L"新建", L"New"},
      {L"全部短语", L"All Phrases"},
      {L"默认分类", L"Default"},
      {L"共 ", L"Total "},
      {L" 条 / 分类 ", L" phrases / "},
      {L" 个", L" categories"},
      {L"；最近错误：", L"; last error: "},
      {L"编辑短语", L"Edit Phrase"},
      {L"删除短语", L"Delete Phrase"},
      {L"上移", L"Move Up"},
      {L"下移", L"Move Down"},
      {L"新建短语", L"New Phrase"},
      {L"删除分类", L"Delete Category"},
      {L"「", L"“"},
      {L"」将被永久删除，此操作不可撤销。",
       L"” will be permanently deleted. This cannot be undone."},
      {L"」删除后：", L"” will be deleted: "},
      {L" 条短语将归入默认分类、", L" phrases will move to Default, "},
      {L" 个子分类将提升为顶级；此操作不可撤销。",
       L" subcategories will be promoted to top level. This cannot be undone."},
      {L"关于 FluxPhrase", L"About FluxPhrase"},
      {L"M2 管理窗口", L"M2 Manager Window"},

      // ---- 导入 / 导出短语库（Task 7）----
      {L"导入短语库", L"Import Library"},
      {L"导出短语库", L"Export Library"},
      {L"导入完成", L"Import complete"},
      {L"导出完成", L"Export complete"},
      {L"导入短语库失败", L"Import failed"},
      {L"导出短语库失败", L"Export failed"},
      {L"无法读取所选文件", L"Cannot read the selected file"},
      {L"不能导出到程序自己的短语库文件", L"Cannot export to the program's own phrase library file"},
      {L"不能导入程序自己的短语库文件", L"Cannot import the program's own phrase library file"},
      {L"确认导入短语库", L"Import the phrase library?"},
      {L"已导出 ", L"Exported "},
      {L" 条短语、", L" phrases, "},
      {L" 个分类到：", L" categories to: "},
      {L"（同名旧文件已备份）", L" (the existing file was backed up)"},
      {L"新增分类 ", L"New categories: "},
      {L" 个（复用 ", L" (reused "},
      {L" 个）", L")"},
      {L"新增短语 ", L"New phrases: "},
      {L" 条（跳过重复 ", L" (skipped duplicates: "},
      {L" 条）", L")"},
      {L"现有数据不会被删除。", L"Existing data will not be deleted."},
      {L"原样恢复（当前短语库为空）", L"Restored as-is (the current library is empty)"},
      {L"FluxPhrase 短语库 (*.yaml)", L"FluxPhrase library (*.yaml)"},
      {L"所有文件 (*.*)", L"All files (*.*)"},

      // ---- 设置卡「数据」页（导入 / 导出 / 整机迁移，1.6.0）----
      {L"数据", L"Data"},
      {L"导入 / 导出", L"Import / Export"},
      {L"导出整机迁移包", L"Export Full Backup"},
      {L"导入整机迁移包", L"Import Full Backup"},
      {L"整机迁移包把短语库和应用设置打包成一个文件，换机后导入即可一键恢复。",
       L"The full backup bundles your phrase library and settings into one file; import it on "
       L"the new machine to restore everything."},
      {L"只导入短语库则只合并短语，不动任何设置。",
       L"Importing the phrase library only merges phrases and leaves your settings untouched."},
      {L"导出迁移包失败", L"Full backup export failed"},
      {L"导入迁移包失败", L"Full backup import failed"},
      {L"迁移包导出完成", L"Full backup exported"},
      {L"迁移包导入完成", L"Full backup imported"},
      {L"已导出整机迁移包到：", L"Full backup exported to: "},
      {L"短语库与设置已恢复", L"Phrase library and settings restored"},
      {L"部分设置需重启后生效", L"Some settings take effect after restart"},
      {L"FluxPhrase 整机迁移包 (*.fluxpkg)", L"FluxPhrase full backup (*.fluxpkg)"},
      {L"确认导入整机迁移包", L"Import the full backup?"},
      {L"迁移包将覆盖当前设置", L"The backup will overwrite your current settings"},

      // ---- 拖拽排序提示 ----
      {L"搜索结果显示中不能拖拽排序，请先清空搜索框再拖",
       L"Cannot drag-sort while search results are shown. Clear the search box first."},
      {L"当前列表没有可拖拽的短语", L"No draggable phrases in the current list"},
      {L"没能确定要拖拽的行，请在列表行上按住左键拖动",
       L"Could not determine the row to drag. Hold the left mouse button on a list row and drag."},
      {L"『全部短语』与『默认分类』不能整体重排，请拖住具体分类节点",
       L"“All Phrases” and “Default” cannot be reordered as a whole. Drag a specific category "
       L"node."},
      {L"没能确定要拖拽的分类节点，请在具体分类节点上按住左键拖动",
       L"Could not determine the category node to drag. Hold the left mouse button on a specific "
       L"category node."},

      // ---- main ----
      {L"检测到已有实例，静默退出（退出码 0）",
       L"Another instance detected; exiting silently (exit code 0)"},
      {L"FluxPhrase 启动，单实例已获取", L"FluxPhrase started; single instance acquired"},
      {L"短语库解析失败，已备份并回退空库: ",
       L"Phrase library parse failed; backed up and fell back to an empty library: "},
      {L"无法应用新的全局热键 ", L"Could not apply the new global hotkey "},
      {L"：\n", L":\n"},
      {L"\n\n原热键 ", L"\n\nThe original hotkey "},
      {L" 保持不变。", L" was kept."},
      {L"；", L"; "},
      {L"快捷键未生效", L"Hotkey not active"},
      {L"托盘宿主启动失败: ", L"Tray host failed to start: "},
      {L"全局热键未生效（", L"Global hotkey not active ("},
      {L"）：", L"): "},
      {L"托盘图标已注册", L"Tray icon registered"},
      {L"管理器窗口创建失败: ", L"Manager window creation failed: "},
      {L"FluxPhrase 退出", L"FluxPhrase exiting"},

      // ---- 短语对话框 ----
      {L"＋ 新建分类…", L"＋ New Category…"},
      {L"内容", L"Content"},
      {L"%d 字", L"%d chars"},

      // ---- 设置对话框 ----
      {L"按下组合键…", L"Press a key combination…"},
      {L"全局热键需要 Ctrl / Alt / Shift / Win 至少一个修饰键",
       L"A global hotkey needs at least one modifier: Ctrl / Alt / Shift / Win"},
      {L"该按键暂不支持，请换一个组合键", L"That key is not supported; use another combination"},
      {L"该组合键不可用，请换一个", L"That combination is unavailable; use another"},
      {L"热键还没设置好：请按下组合键，或按 Esc 放弃本次修改",
       L"Hotkey not set yet: press a combination, or press Esc to discard this change"},
      {L"热键无效：请用 Ctrl/Alt/Shift/Win + 按键 的组合",
       L"Invalid hotkey: use Ctrl/Alt/Shift/Win + a key"},
      {L"上屏方式", L"Injection mode"},
      {L"日志级别", L"Log level"},
      {L"唤出热键", L"Hotkey"},
      {L"点击输入框，按下组合键（Ctrl/Alt/Shift/Win + 键）",
       L"Click the box, then press a combination (Ctrl/Alt/Shift/Win + key)"},
      {L"数据目录", L"Data directory"},
      {L"剪贴板粘贴", L"Clipboard paste"},
      {L"逐字输入", L"Type characters"},
      {L"上屏失败：短语内容为空", L"Inject failed: the phrase is empty"},
      {L"上屏失败：没有拿到前台窗口", L"Inject failed: no foreground window"},
      {L"上屏失败：当前是系统安全桌面（如管理员确认框），无法上屏",
       L"Inject failed: the system secure desktop is active (e.g. an administrator prompt)"},
      {L"目标窗口以管理员身份运行，已把短语复制到剪贴板，请在目标窗口按 Ctrl+V 粘贴",
       L"The target window runs as administrator; the phrase was copied to the clipboard, press Ctrl+V "
       L"there"},
      {L"目标窗口以管理员身份运行，且剪贴板里是图片/文件等无法还原的内容，已取消上屏以免破坏你的剪贴板",
       L"The target window runs as administrator and the clipboard holds images/files that cannot be "
       L"restored; the inject was cancelled to keep your clipboard intact"},
      {L"目标窗口以管理员身份运行，且剪贴板被其它程序占用，已取消上屏",
       L"The target window runs as administrator and the clipboard is locked by another program; the "
       L"inject was cancelled"},
      {L"剪贴板里是图片/文件等非文本内容，已改用逐字输入（你的剪贴板没被改动）",
       L"The clipboard holds images/files (non-text); switched to typing the characters (your clipboard "
       L"was left untouched)"},
      {L"剪贴板被其它程序占用，已改用逐字输入",
       L"The clipboard is locked by another program; switched to typing the characters"},
      {L"粘贴没有成功，已改用逐字输入", L"The paste did not work; switched to typing the characters"},
      {L"上屏失败：逐字输入也没有成功", L"Inject failed: typing the characters did not work either"},
      {L"当前是远程桌面会话，上屏可能受影响",
       L"This is a remote desktop session, so injecting may not work"},
      {L"已降级为逐字输入", L"Fell back to typing the characters"},
      {L"当前全局热键未生效（已被其他程序占用），请重新设置",
       L"The current global hotkey is not active (taken by another program); please set it again"},
      {L"界面语言", L"Language"},
      {L"跟随系统", L"Follow system"},
      {L"简体中文", L"Chinese (Simplified)"},
      {L"英文", L"English"},
      {L"开机启动", L"Start with Windows"},
      {L"关于", L"About"},
      {L"版本", L"Version"},
      {L"GitHub 仓库", L"GitHub repository"},
      {L"检查更新", L"Check for updates"},
      {L"更新", L"Update"},
      {L"重试", L"Retry"},
      {L"正在检查更新…", L"Checking for updates…"},
      {L"已是最新版本", L"Up to date"},
      {L"发现新版本", L"New version available"},
      {L"正在下载更新…", L"Downloading update…"},
      {L"下载完成，正在启动安装程序…", L"Download complete, launching the installer…"},
      {L"更新失败：", L"Update failed: "},
      {L"无法连接更新服务器（错误码 ", L"Cannot reach the update server (error code "},
      {L"更新服务器返回 HTTP ", L"The update server returned HTTP "},
      {L"更新清单解析失败", L"Could not parse the update manifest"},
      {L"下载更新失败（错误码 ", L"Update download failed (error code "},
      {L"无法保存更新文件（错误码 ", L"Cannot save the update file (error code "},
      {L"更新文件校验失败（SHA-256 不匹配）",
       L"Update file verification failed (SHA-256 mismatch)"},
      {L"无法启动安装程序（可能已取消管理员授权）",
       L"Could not launch the installer (the administrator prompt may have been cancelled)"},

      // ---- 托盘宿主 ----
      {L"RegisterClassExW 失败", L"RegisterClassExW failed"},
      {L"CreateWindowExW 失败", L"CreateWindowExW failed"},
      {L"热键格式无效（需形如 Ctrl+Shift+K）",
       L"Invalid hotkey format (expected e.g. Ctrl+Shift+K)"},
      {L"托盘宿主尚未启动", L"Tray host is not running yet"},
      {L"该组合键已被其他程序占用", L"That combination is already used by another program"},
      {L"检测全局热键失败（错误码 ", L"Global hotkey check failed (error code "},
      {L"）", L")"},
      {L"注册全局热键失败（错误码 ", L"Global hotkey registration failed (error code "},
      {L"FluxPhrase 快捷键冲突", L"FluxPhrase Hotkey Conflict"},
      {L"全局热键 ", L"Global hotkey "},
      {L" 已被其他程序占用，当前不生效。可在「设置」里更换。",
       L" is already used by another program and is not active. Change it in “Settings”."},

      // ---- 安装/卸载提示（.nsi 之外不引用，留此备查） ----
      {L"FluxPhrase 短语", L"FluxPhrase Phrases"},
  };

  for (const Entry& entry : kTable) {
    if (wcscmp(entry.zh, zh) == 0) return entry.en;
  }
  return zh;
}

}  // namespace fluxphrase::i18n

// 全局引入，省去每个 .cpp 写 using（只会引入一个函数名，风险可忽略）。
using fluxphrase::i18n::Tr;