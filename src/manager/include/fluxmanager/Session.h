#pragma once
#include <functional>
#include <string>
#include <vector>

#include "phrasecore/LibraryMerge.h"
#include "phrasecore/Model.h"

namespace fluxmanager {

class Session {
 public:
  // 保存函数：成功 true；失败 false 且 err 写入原因。默认 = SaveLibraryAtomic(path_, lib, err)。
  using SaveFn = std::function<bool(const phrasecore::Library&, std::wstring*)>;

  Session(phrasecore::Library initial, std::wstring path);

  const phrasecore::Library& library() const;          // 只读快照引用
  const std::vector<const phrasecore::Phrase*>& visible() const;  // 当前可见短语（指针指向 library()）
  const std::wstring& last_error() const;              // 最近一次错误（成功路径不清空亦可）
  const std::wstring& path() const;                    // 短语库文件路径（导出时用来拒绝写回自己的库）

  void SetSaveFn(SaveFn fn);                           // 供测试注入失败
  void SetSelectedCategory(int64_t category_id);       // -1 = 全部，0 = 默认分类
  void SetSearch(const std::wstring& query);            // 空 = 不过滤

  bool AddPhrase(const std::wstring& content, const std::wstring& code, int64_t category_id);
  bool UpdatePhrase(int64_t id, const std::wstring& content, const std::wstring& code);
  bool DeletePhrase(int64_t id);
  bool MovePhrase(int64_t id, int64_t category_id);
  bool AddCategory(const std::wstring& name, int64_t parent_id);
  bool RenameCategory(int64_t id, const std::wstring& name);
  bool DeleteCategory(int64_t id);

  // 无损导入：把 incoming 合并进当前库（当前库为空 ⇒ 原样恢复，连 id 一起还原）。
  // 走 Mutate：写盘失败自动回滚，现有库不受影响。stats 可为 nullptr。
  bool ImportLibrary(const phrasecore::Library& incoming, phrasecore::LibraryMergeStats* stats);

  // 重排（Task 6）。ordered_ids 必须是 scope 全量成员的显示序排列：
  //   ReorderPhrases   —— scope = category_id 下的**全部**短语（含未选中/被搜索过滤的），
  //                        不是 visible() 的子集（全部短语视图下 visible 跨分类混合）。
  //   ReorderAllPhrases —— scope = 全库全部短语（「全部短语」视图整表平铺重排），
  //                        按序赋 sort = 1..N，与分类归属无关。
  //   ReorderCategories —— scope = parent_id 下的全部同级分类。
  // 搜索状态下短语重排被拒绝（见实现内 D-5 注释）；分类重排不受搜索态影响（D-3）。
  bool ReorderPhrases(int64_t category_id, const std::vector<int64_t>& ordered_ids);
  bool ReorderAllPhrases(const std::vector<int64_t>& ordered_ids);
  bool ReorderCategories(int64_t parent_id, const std::vector<int64_t>& ordered_ids);

 private:
  bool Mutate(const std::function<bool()>& op);   // 快照 → op → 失败回滚 → 成功写穿 → 重算 visible
  void RecomputeVisible();

  phrasecore::Library library_;
  std::wstring path_;
  SaveFn save_fn_;
  std::wstring last_error_;
  std::wstring search_;
  int64_t selected_category_ = -1;
  std::vector<const phrasecore::Phrase*> visible_;
};

}  // namespace fluxmanager
