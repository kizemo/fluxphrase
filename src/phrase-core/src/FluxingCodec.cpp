#include "phrasecore/FluxingCodec.h"
#include <windows.h>
#include <fstream>
#include <iterator>

namespace phrasecore {

namespace {

std::wstring YamlTrim(const std::wstring& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r'))
    ++a;
  while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r'))
    --b;
  return s.substr(a, b - a);
}

std::wstring YamlUnquote(const std::wstring& s) {
  std::wstring t = YamlTrim(s);
  if (t.size() >= 2 && t.front() == L'"' && t.back() == L'"') {
    return t.substr(1, t.size() - 2);
  }
  if (t.size() >= 2 && t.front() == L'\'' && t.back() == L'\'') {
    return t.substr(1, t.size() - 2);
  }
  return t;
}

}  // namespace

bool LoadFluxingYaml(const std::wstring& path,
                     std::vector<FluxingPhrase>& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;

  std::string content((std::istreambuf_iterator<char>(f)),
                       std::istreambuf_iterator<char>());
  if (content.size() >= 3 && (unsigned char)content[0] == 0xEF &&
      (unsigned char)content[1] == 0xBB && (unsigned char)content[2] == 0xBF) {
    content = content.substr(3);
  }

  std::wstring wtext;
  if (!content.empty()) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, content.c_str(),
                                    (int)content.size(), nullptr, 0);
    if (wlen > 0) {
      wtext.resize(wlen);
      MultiByteToWideChar(CP_UTF8, 0, content.c_str(),
                          (int)content.size(), &wtext[0], wlen);
    }
  }

  out.clear();
  size_t pos = 0;
  FluxingPhrase cur;
  bool inPhrase = false;
  while (pos <= wtext.size()) {
    size_t eol = wtext.find(L'\n', pos);
    if (eol == std::wstring::npos) eol = wtext.size();
    std::wstring line = wtext.substr(pos, eol - pos);
    if (!line.empty() && line.back() == L'\r') line.pop_back();
    pos = eol + 1;

    auto trimmed = YamlTrim(line);
    if (trimmed.empty() || trimmed[0] == L'#') continue;

    if (trimmed.size() >= 2 && trimmed[0] == L'-' &&
        (trimmed[1] == L' ' || trimmed[1] == L'\t')) {
      if (inPhrase) out.push_back(cur);
      cur = FluxingPhrase();
      inPhrase = true;

      auto rest = trimmed.substr(2);
      auto trimmedRest = YamlTrim(rest);
      if (trimmedRest.size() >= 9 &&
          trimmedRest.substr(0, 9) == L"category:") {
        cur.category = YamlUnquote(trimmedRest.substr(9));
      } else if (trimmedRest.size() >= 5 &&
                 trimmedRest.substr(0, 5) == L"text:") {
        cur.text = YamlUnquote(trimmedRest.substr(5));
      }
    } else if (inPhrase) {
      auto trimmedFull = YamlTrim(line);
      if (trimmedFull.size() >= 9 &&
          trimmedFull.substr(0, 9) == L"category:") {
        cur.category = YamlUnquote(trimmedFull.substr(9));
      } else if (trimmedFull.size() >= 5 &&
                 trimmedFull.substr(0, 5) == L"text:") {
        cur.text = YamlUnquote(trimmedFull.substr(5));
      } else if (!trimmedFull.empty() && trimmedFull[0] != L'-' &&
                 trimmedFull[0] != L'#') {
        cur.text = trimmedFull;
      }
    }
    if (pos > wtext.size()) break;
  }
  if (inPhrase) out.push_back(cur);
  return true;
}

bool SaveFluxingYaml(const std::wstring& path,
                     const std::vector<FluxingPhrase>& data) {
  std::string utf8;
  utf8 += "\xEF\xBB\xBF";  // UTF-8 BOM

  auto appendLine = [&utf8](const std::wstring& wline) {
    int len = WideCharToMultiByte(CP_UTF8, 0, wline.c_str(),
                                  (int)wline.size(), nullptr, 0,
                                  nullptr, nullptr);
    if (len > 0) {
      std::string buf(len, 0);
      WideCharToMultiByte(CP_UTF8, 0, wline.c_str(),
                          (int)wline.size(), &buf[0], len, nullptr, nullptr);
      utf8 += buf;
    }
    utf8 += "\r\n";
  };

  for (const auto& p : data) {
    if (!p.category.empty()) {
      appendLine(L"- category: \"" + p.category + L"\"");
      appendLine(L"  text: \"" + p.text + L"\"");
    } else if (!p.text.empty()) {
      appendLine(L"- text: \"" + p.text + L"\"");
    }
  }

  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f.write(utf8.c_str(), utf8.size());
  f.close();
  return f.good();
}

}  // namespace phrasecore