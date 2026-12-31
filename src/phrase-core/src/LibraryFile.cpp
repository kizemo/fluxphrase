#include "phrasecore/LibraryFile.h"

#include <yaml-cpp/yaml.h>

#include <cstring>
#include <fstream>
#include <iterator>

#include "phrasecore/Utf8.h"

namespace phrasecore {

namespace {

void SetErr(std::wstring* err, const wchar_t* text) {
  if (err != nullptr) *err = text;
}

}  // namespace

bool SerializeLibraryFile(const Library& lib, std::string* bytes) {
  if (bytes == nullptr) return false;
  YAML::Emitter emitter;
  emitter << YAML::BeginMap;
  emitter << YAML::Key << "format" << YAML::Value << WideToUtf8(std::wstring(kLibraryFormatTag));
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
  bytes->assign(data, data + std::strlen(data));
  bytes->push_back('\n');
  return true;
}

bool ParseLibraryBytes(const std::string& bytes, Library* out, std::wstring* err) {
  if (out == nullptr) {
    SetErr(err, L"ParseLibraryBytes: out is null");
    return false;
  }
  std::string text = bytes;
  if (text.size() >= 3 && (unsigned char)text[0] == 0xEF &&
      (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) {
    text = text.substr(3);  // 容忍带 BOM 的文件
  }
  try {
    YAML::Node root = YAML::Load(text);
    if (!root.IsMap()) {
      SetErr(err, L"文件内容不是短语库（顶层不是映射）");
      return false;
    }
    if (!root["version"]) {
      SetErr(err, L"这不是 FluxPhrase 短语库文件（缺少 version 字段）");
      return false;
    }
    if (root["version"].as<int>() != 1) {
      SetErr(err, L"短语库版本不受支持（只支持 version 1）");
      return false;
    }
    if (root["format"]) {
      const std::string tag = root["format"].as<std::string>();
      if (tag != "fluxphrase-library") {
        SetErr(err, L"这不是 FluxPhrase 短语库文件（format 标记不匹配）");
        return false;
      }
    }
    Library tmp;
    if (root["next_id"]) tmp.next_id = root["next_id"].as<int64_t>();
    if (root["categories"]) {
      if (!root["categories"].IsSequence()) {
        SetErr(err, L"短语库结构损坏：categories 不是列表");
        return false;
      }
      for (const auto& n : root["categories"]) {
        if (!n.IsMap()) {
          SetErr(err, L"短语库结构损坏：分类项不是映射");
          return false;
        }
        Category c;
        if (n["id"]) c.id = n["id"].as<int64_t>();
        if (n["name"]) c.name = Utf8ToWide(n["name"].as<std::string>());
        if (n["parent_id"]) c.parent_id = n["parent_id"].as<int64_t>();
        if (n["sort"]) c.sort = n["sort"].as<int>();
        if (c.name.empty()) {
          SetErr(err, L"短语库结构损坏：有分类没有名字");
          return false;
        }
        tmp.categories.push_back(std::move(c));
      }
    }
    if (root["phrases"]) {
      if (!root["phrases"].IsSequence()) {
        SetErr(err, L"短语库结构损坏：phrases 不是列表");
        return false;
      }
      for (const auto& n : root["phrases"]) {
        if (!n.IsMap()) {
          SetErr(err, L"短语库结构损坏：短语项不是映射");
          return false;
        }
        if (!n["content"]) {
          SetErr(err, L"短语库结构损坏：有短语缺少 content 字段");
          return false;
        }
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
    *out = std::move(tmp);
    SetErr(err, L"");
    return true;
  } catch (const YAML::Exception&) {
    SetErr(err, L"短语库文件解析失败（内容不是合法的 YAML）");
    return false;
  }
}

bool ParseLibraryFile(const std::wstring& path, Library* out, std::wstring* err) {
  if (path.empty()) {
    SetErr(err, L"路径为空");
    return false;
  }
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    SetErr(err, L"无法打开所选文件");
    return false;
  }
  const std::string bytes((std::istreambuf_iterator<char>(f)),
                          std::istreambuf_iterator<char>());
  return ParseLibraryBytes(bytes, out, err);
}

}  // namespace phrasecore
