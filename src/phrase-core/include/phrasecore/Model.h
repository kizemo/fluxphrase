#pragma once
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace phrasecore {

struct Category {
  int64_t id = 0;
  std::wstring name;
  int64_t parent_id = 0;  // 0 = 顶级
  int sort = 0;
};

struct Phrase {
  int64_t id = 0;
  std::wstring content;
  std::wstring code;        // FluxPhrase 自有可选字段；Fluxing 导入无来源，置空
  int64_t category_id = 0;  // 0 = 虚拟默认分类（不占分类表行）
  int sort = 0;
  int64_t create_time = 0;  // epoch 秒
  int64_t update_time = 0;
};

struct Library {
  std::vector<Category> categories;
  std::vector<Phrase> phrases;
  int64_t next_id = 1;

  int64_t AllocId();
  Category* FindCategory(int64_t id);
  const Category* FindCategory(int64_t id) const;
  Category* FindCategoryByName(const std::wstring& name);
  Phrase* FindPhrase(int64_t id);
  const Phrase* FindPhrase(int64_t id) const;

  Phrase& AddPhrase(const std::wstring& content, int64_t category_id);
  bool UpdatePhrase(int64_t id, const std::wstring& content, const std::wstring& code);
  bool DeletePhrase(int64_t id);
  bool MovePhrase(int64_t id, int64_t category_id);

  Category& AddCategory(const std::wstring& name, int64_t parent_id);
  bool RenameCategory(int64_t id, const std::wstring& name);
  bool DeleteCategory(int64_t id);  // 成员短语归 0；子分类提升顶级；id=0 拒绝

  // 重排：ordered_ids 必须恰为 scope 内成员的一个排列（scope 由 category_id /
  // parent_id 决定，0 分别表示默认分类 / 顶级）。校验失败不修改任何字段。
  bool ReorderPhrases(int64_t category_id,
                      const std::vector<int64_t>& ordered_ids);
  // 全库短语平铺重排（「全部短语」视图）：ordered_ids 必须是全部短语的一个排列，
  // 按序赋 sort = 1..N，与分类归属无关。校验失败不修改任何字段。
  bool ReorderAllPhrases(const std::vector<int64_t>& ordered_ids);
  bool ReorderCategories(int64_t parent_id,
                         const std::vector<int64_t>& ordered_ids);
};

int64_t NowEpochSeconds();

// 只序列化到流（不 flush/close）；返回写完后流是否仍健康
bool WriteLibraryYaml(std::ostream& out, const Library& lib);
// flush + close 后返回最终是否成功（磁盘满等 flush 期错误在此暴露）
bool CommitStream(std::ostream& out);

// library.yaml：UTF-8 无 BOM，version: 1。
bool SaveLibrary(const std::wstring& path, const Library& lib);
bool LoadLibrary(const std::wstring& path, Library& out);

// 损坏文件 best-effort 备份：<path>.corrupt-<epoch>。成功返回 true。
bool BackupCorruptFile(const std::wstring& path);

}  // namespace phrasecore
