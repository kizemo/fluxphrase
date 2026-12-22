#include "phrasecore/Model.h"
#include "phrasecore/Utf8.h"
#include <yaml-cpp/yaml.h>
#include <chrono>
#include <cstring>
#include <fstream>
#include <ostream>
#include <sstream>
#include <streambuf>

namespace phrasecore {

int64_t NowEpochSeconds() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

int64_t Library::AllocId() { return next_id++; }

Category* Library::FindCategory(int64_t id) {
  for (auto& c : categories)
    if (c.id == id) return &c;
  return nullptr;
}

const Category* Library::FindCategory(int64_t id) const {
  for (const auto& c : categories)
    if (c.id == id) return &c;
  return nullptr;
}

Category* Library::FindCategoryByName(const std::wstring& name) {
  for (auto& c : categories)
    if (c.name == name) return &c;
  return nullptr;
}

Phrase* Library::FindPhrase(int64_t id) {
  for (auto& p : phrases)
    if (p.id == id) return &p;
  return nullptr;
}

const Phrase* Library::FindPhrase(int64_t id) const {
  for (const auto& p : phrases)
    if (p.id == id) return &p;
  return nullptr;
}

Phrase& Library::AddPhrase(const std::wstring& content, int64_t category_id) {
  Phrase p;
  p.id = AllocId();
  p.content = content;
  p.category_id = category_id;
  int max_sort = 0;
  for (const auto& q : phrases)
    if (q.category_id == category_id && q.sort > max_sort) max_sort = q.sort;
  p.sort = max_sort + 1;
  p.create_time = NowEpochSeconds();
  p.update_time = p.create_time;
  phrases.push_back(std::move(p));
  return phrases.back();
}

bool Library::UpdatePhrase(int64_t id, const std::wstring& content,
                           const std::wstring& code) {
  Phrase* p = FindPhrase(id);
  if (!p) return false;
  p->content = content;
  p->code = code;
  p->update_time = NowEpochSeconds();
  return true;
}

bool Library::DeletePhrase(int64_t id) {
  for (auto it = phrases.begin(); it != phrases.end(); ++it) {
    if (it->id == id) {
      phrases.erase(it);
      return true;
    }
  }
  return false;
}

bool Library::MovePhrase(int64_t id, int64_t category_id) {
  Phrase* p = FindPhrase(id);
  if (!p) return false;
  if (category_id != 0 && !FindCategory(category_id)) return false;
  p->category_id = category_id;
  int max_sort = 0;
  for (const auto& q : phrases)
    if (q.category_id == category_id && q.id != id && q.sort > max_sort)
      max_sort = q.sort;
  p->sort = max_sort + 1;
  p->update_time = NowEpochSeconds();
  return true;
}

Category& Library::AddCategory(const std::wstring& name, int64_t parent_id) {
  Category c;
  c.id = AllocId();
  c.name = name;
  c.parent_id = parent_id;
  int max_sort = 0;
  for (const auto& q : categories)
    if (q.parent_id == parent_id && q.sort > max_sort) max_sort = q.sort;
  c.sort = max_sort + 1;
  categories.push_back(std::move(c));
  return categories.back();
}

bool Library::RenameCategory(int64_t id, const std::wstring& name) {
  Category* c = FindCategory(id);
  if (!c || id == 0) return false;
  c->name = name;
  return true;
}

bool Library::DeleteCategory(int64_t id) {
  if (id == 0) return false;  // 虚拟默认分类不可删
  for (auto it = categories.begin(); it != categories.end(); ++it) {
    if (it->id == id) {
      for (auto& c : categories)
        if (c.parent_id == id) c.parent_id = 0;  // 子分类提升顶级
      for (auto& p : phrases)
        if (p.category_id == id) p.category_id = 0;  // 成员短语归默认
      categories.erase(it);
      return true;
    }
  }
  return false;
}

// ---- 重排 ----
// 先按 scope 全量校验，任一不满足立即返回 false，不写任何字段。

bool Library::ReorderPhrases(int64_t category_id,
                             const std::vector<int64_t>& ordered_ids) {
  std::vector<int64_t> scope;
  for (const auto& p : phrases)
    if (p.category_id == category_id) scope.push_back(p.id);
  if (ordered_ids.size() != scope.size()) return false;
  for (size_t i = 0; i < ordered_ids.size(); ++i) {
    bool in_scope = false;
    for (size_t j = 0; j < scope.size(); ++j)
      if (scope[j] == ordered_ids[i]) {
        in_scope = true;
        break;
      }
    if (!in_scope) return false;
    for (size_t j = 0; j < i; ++j)
      if (ordered_ids[j] == ordered_ids[i]) return false;  // 重复
  }
  for (size_t i = 0; i < ordered_ids.size(); ++i) {
    Phrase* p = FindPhrase(ordered_ids[i]);
    p->sort = static_cast<decltype(p->sort)>(i + 1);
  }
  return true;
}

bool Library::ReorderAllPhrases(const std::vector<int64_t>& ordered_ids) {
  if (ordered_ids.size() != phrases.size()) return false;
  for (size_t i = 0; i < ordered_ids.size(); ++i) {
    bool in_scope = false;
    for (const auto& p : phrases)
      if (p.id == ordered_ids[i]) {
        in_scope = true;
        break;
      }
    if (!in_scope) return false;
    for (size_t j = 0; j < i; ++j)
      if (ordered_ids[j] == ordered_ids[i]) return false;  // 重复
  }
  for (size_t i = 0; i < ordered_ids.size(); ++i) {
    Phrase* p = FindPhrase(ordered_ids[i]);
    p->sort = static_cast<decltype(p->sort)>(i + 1);
  }
  return true;
}

bool Library::ReorderCategories(int64_t parent_id,
                                const std::vector<int64_t>& ordered_ids) {
  std::vector<int64_t> scope;
  for (const auto& c : categories)
    if (c.parent_id == parent_id) scope.push_back(c.id);
  if (ordered_ids.size() != scope.size()) return false;
  for (size_t i = 0; i < ordered_ids.size(); ++i) {
    bool in_scope = false;
    for (size_t j = 0; j < scope.size(); ++j)
      if (scope[j] == ordered_ids[i]) {
        in_scope = true;
        break;
      }
    if (!in_scope) return false;
    for (size_t j = 0; j < i; ++j)
      if (ordered_ids[j] == ordered_ids[i]) return false;  // 重复
  }
  for (size_t i = 0; i < ordered_ids.size(); ++i) {
    Category* c = FindCategory(ordered_ids[i]);
    c->sort = static_cast<decltype(c->sort)>(i + 1);
  }
  return true;
}

bool BackupCorruptFile(const std::wstring& path) {
  std::wstring backup = path + L".corrupt-" + std::to_wstring(NowEpochSeconds());
  return CopyFileW(path.c_str(), backup.c_str(), FALSE) != 0;
}

bool WriteLibraryYaml(std::ostream& out, const Library& lib) {
  YAML::Emitter emitter;
  emitter << YAML::BeginMap;
  emitter << YAML::Key << "version" << YAML::Value << 1;
  emitter << YAML::Key << "next_id" << YAML::Value << lib.next_id;
  emitter << YAML::Key << "categories" << YAML::Value << YAML::BeginSeq;
  for (const auto& c : lib.categories) {
    emitter << YAML::BeginMap;
    emitter << YAML::Key << "id" << YAML::Value << c.id;
    emitter << YAML::Key << "name" << YAML::Value << WideToUtf8(c.name);
    emitter << YAML::Key << "parent_id" << YAML::Value << c.parent_id;
    emitter << YAML::Key << "sort" << YAML::Value << c.sort;
    emitter << YAML::EndMap;
  }
  emitter << YAML::EndSeq;
  emitter << YAML::Key << "phrases" << YAML::Value << YAML::BeginSeq;
  for (const auto& p : lib.phrases) {
    emitter << YAML::BeginMap;
    emitter << YAML::Key << "id" << YAML::Value << p.id;
    emitter << YAML::Key << "content" << YAML::Value << WideToUtf8(p.content);
    emitter << YAML::Key << "code" << YAML::Value << WideToUtf8(p.code);
    emitter << YAML::Key << "category_id" << YAML::Value << p.category_id;
    emitter << YAML::Key << "sort" << YAML::Value << p.sort;
    emitter << YAML::Key << "create_time" << YAML::Value << p.create_time;
    emitter << YAML::Key << "update_time" << YAML::Value << p.update_time;
    emitter << YAML::EndMap;
  }
  emitter << YAML::EndSeq;
  emitter << YAML::EndMap;
  if (!emitter.good()) return false;
  const char* data = emitter.c_str();
  out.write(data, (std::streamsize)std::strlen(data));
  out.put('\n');
  return out.good();
}

bool CommitStream(std::ostream& out) {
  out.flush();
  const bool flushed_ok = out.good();
  // MSVC 的 std::basic_ostream 没有 close()（标准自 C++11 起才补齐，本工具链未实现），
  // 只有 std::ofstream 有；能定位到文件流时关闭并取关闭期错误（close 失败置 failbit）。
  if (std::ofstream* ofs = dynamic_cast<std::ofstream*>(&out)) {
    ofs->close();
    return flushed_ok && !ofs->fail();
  }
  return flushed_ok;
}

bool SaveLibrary(const std::wstring& path, const Library& lib) {
  std::ostringstream buf;
  if (!WriteLibraryYaml(buf, lib)) return false;  // 序列化失败时不触碰旧文件
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f << buf.str();
  return CommitStream(f);
}

bool LoadLibrary(const std::wstring& path, Library& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;  // 缺文件：false，不备份
  try {
    YAML::Node root = YAML::Load(f);
    if (!root.IsMap()) {
      BackupCorruptFile(path);
      return false;
    }
    if (!root["version"] || root["version"].as<int>() != 1) {
      BackupCorruptFile(path);
      return false;
    }
    Library tmp;
    if (root["next_id"]) tmp.next_id = root["next_id"].as<int64_t>();
    if (root["categories"] && root["categories"].IsSequence()) {
      for (const auto& n : root["categories"]) {
        if (!n.IsMap()) continue;
        Category c;
        if (n["id"]) c.id = n["id"].as<int64_t>();
        if (n["name"]) c.name = Utf8ToWide(n["name"].as<std::string>());
        if (n["parent_id"]) c.parent_id = n["parent_id"].as<int64_t>();
        if (n["sort"]) c.sort = n["sort"].as<int>();
        tmp.categories.push_back(std::move(c));
      }
    }
    if (root["phrases"] && root["phrases"].IsSequence()) {
      for (const auto& n : root["phrases"]) {
        if (!n.IsMap()) continue;
        if (!n["content"]) continue;  // 缺 content 的条目跳过
        Phrase p;
        if (n["id"]) p.id = n["id"].as<int64_t>();
        p.content = Utf8ToWide(n["content"].as<std::string>());
        if (n["code"]) p.code = Utf8ToWide(n["code"].as<std::string>());
        if (n["category_id"]) p.category_id = n["category_id"].as<int64_t>();
        if (n["sort"]) p.sort = n["sort"].as<int>();
        if (n["create_time"]) p.create_time = n["create_time"].as<int64_t>();
        if (n["update_time"]) p.update_time = n["update_time"].as<int64_t>();
        tmp.phrases.push_back(std::move(p));
      }
    }
    int64_t max_id = 0;
    for (const auto& c : tmp.categories)
      if (c.id > max_id) max_id = c.id;
    for (const auto& p : tmp.phrases)
      if (p.id > max_id) max_id = p.id;
    if (tmp.next_id <= max_id) tmp.next_id = max_id + 1;
    out = std::move(tmp);
    return true;
  } catch (const YAML::Exception&) {
    BackupCorruptFile(path);
    return false;
  }
}

}  // namespace phrasecore
