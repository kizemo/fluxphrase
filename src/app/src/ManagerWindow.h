#pragma once

// 管理器主窗口：菜单 + 搜索 + 分类树 + 短语列表 + 空态 + 状态栏。
// 窗口懒创建、关闭仅隐藏（常驻托盘）；Session 由 main 持有，窗口只借用。

#include <windows.h>

#include <commctrl.h>

#include <cstdint>
#include <string>

#include "fluxmanager/Session.h"

namespace fluxphrase::app {

class ManagerWindow {
 public:
  ManagerWindow() = default;
  ~ManagerWindow();

  ManagerWindow(const ManagerWindow&) = delete;
  ManagerWindow& operator=(const ManagerWindow&) = delete;

  void SetSession(fluxmanager::Session* session) { session_ = session; }

  // 注册窗口类（幂等）并按需创建窗口，随后显示到前台。失败返回 false 并写 *error。
  bool Show(HINSTANCE instance, std::wstring* error);

  HWND hwnd() const { return hwnd_; }

 private:
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

  void CreateChildren(HWND hwnd);
  void ApplyFont(HFONT font);
  void BuildMenu(HWND hwnd);
  void Layout();
  void RefreshTree();
  void RefreshList();
  void RefreshStatus();
  void RefreshEmptyState();
  void OnSearchChanged();
  void OnTreeSelection(NMTREEVIEWW* tv);
  void OnInitMenuPopup(HMENU menu);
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

  HWND hwnd_ = nullptr;
  HWND search_ = nullptr;
  HWND tree_ = nullptr;
  HWND list_ = nullptr;
  HWND empty_ = nullptr;
  HWND status_ = nullptr;
  HFONT font_ = nullptr;
  int dpi_ = 96;
  bool syncing_tree_ = false;
  // 树当前选中分类的镜像：-1 全部、0 默认、>0 真实分类（命令路由用）。
  int64_t current_category_id_ = -1;
  fluxmanager::Session* session_ = nullptr;
};

}  // namespace fluxphrase::app
