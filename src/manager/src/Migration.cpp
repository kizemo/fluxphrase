#include "fluxmanager/Migration.h"

#include <windows.h>

#include <fstream>
#include <iterator>
#include <string>

#include "fluxmanager/AtomicFile.h"
#include "phrasecore/LibraryFile.h"

namespace fluxmanager {

namespace {

constexpr char kB64Alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
constexpr char kPackageHeader[] = "FLUXPHRASE-MIGRATION-1";

int B64Value(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

// 版本号等窄化：只保留 ASCII，其余退化成 '?'。
std::string NarrowAscii(const std::wstring& text) {
  std::string out;
  out.reserve(text.size());
  for (wchar_t c : text) {
    out.push_back((c >= 0 && c < 128) ? static_cast<char>(c) : '?');
  }
  return out;
}

std::wstring WideAscii(const std::string& text) {
  std::wstring out;
  out.reserve(text.size());
  for (char c : text) {
    out.push_back(static_cast<unsigned char>(c) < 128 ? static_cast<wchar_t>(c) : L'?');
  }
  return out;
}

}  // namespace

std::string Base64Encode(const std::string& bytes) {
  std::string out;
  out.reserve(((bytes.size() + 2) / 3) * 4);
  size_t i = 0;
  const size_t n = bytes.size();
  while (i + 2 < n) {
    const unsigned int v = (static_cast<unsigned char>(bytes[i]) << 16) |
                           (static_cast<unsigned char>(bytes[i + 1]) << 8) |
                           static_cast<unsigned char>(bytes[i + 2]);
    out.push_back(kB64Alphabet[(v >> 18) & 0x3F]);
    out.push_back(kB64Alphabet[(v >> 12) & 0x3F]);
    out.push_back(kB64Alphabet[(v >> 6) & 0x3F]);
    out.push_back(kB64Alphabet[v & 0x3F]);
    i += 3;
  }
  const size_t rest = n - i;
  if (rest == 1) {
    const unsigned int v = static_cast<unsigned char>(bytes[i]) << 16;
    out.push_back(kB64Alphabet[(v >> 18) & 0x3F]);
    out.push_back(kB64Alphabet[(v >> 12) & 0x3F]);
    out.push_back('=');
    out.push_back('=');
  } else if (rest == 2) {
    const unsigned int v = (static_cast<unsigned char>(bytes[i]) << 16) |
                           (static_cast<unsigned char>(bytes[i + 1]) << 8);
    out.push_back(kB64Alphabet[(v >> 18) & 0x3F]);
    out.push_back(kB64Alphabet[(v >> 12) & 0x3F]);
    out.push_back(kB64Alphabet[(v >> 6) & 0x3F]);
    out.push_back('=');
  }
  return out;
}

bool Base64Decode(const std::string& text, std::string* out) {
  if (out == nullptr) return false;
  std::string decoded;
  decoded.reserve((text.size() / 4) * 3 + 3);
  unsigned int buf = 0;
  int bits = 0;
  int pad = 0;
  size_t counted = 0;
  for (char c : text) {
    if (c == '\r' || c == '\n' || c == ' ' || c == '\t') continue;
    ++counted;
    if (c == '=') {
      ++pad;
      continue;
    }
    if (pad > 0) return false;  // 填充之后不允许再出现数据
    const int v = B64Value(c);
    if (v < 0) return false;
    buf = (buf << 6) | static_cast<unsigned int>(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      decoded.push_back(static_cast<char>((buf >> bits) & 0xFF));
    }
  }
  if (counted % 4 != 0) return false;  // 长度必须是 4 的倍数
  if (bits >= 6) return false;          // 余下 6 位以上 ⇒ 长度不合法
  if (bits > 0 && ((buf & ((1u << bits) - 1u)) != 0u)) return false;  // 填充位必须为 0
  *out = std::move(decoded);
  return true;
}

std::string BuildMigrationPackageBytes(const phrasecore::Library& lib,
                                       const std::string& config_bytes,
                                       const std::wstring& app_version) {
  std::string library_bytes;
  if (!phrasecore::SerializeLibraryFile(lib, &library_bytes)) return std::string();
  std::string out;
  out.reserve(library_bytes.size() * 4 / 3 + config_bytes.size() * 4 / 3 + 128);
  out += kPackageHeader;
  out += "\napp: ";
  out += NarrowAscii(app_version);
  out += "\nlibrary: ";
  out += Base64Encode(library_bytes);
  out += "\nconfig: ";
  out += Base64Encode(config_bytes);
  out += "\n";
  return out;
}

bool ParseMigrationPackageBytes(const std::string& bytes, MigrationPackage* out,
                                 std::wstring* err) {
  if (out == nullptr) {
    if (err != nullptr) *err = L"ParseMigrationPackageBytes: out is null";
    return false;
  }
  bool seen_header = false;
  bool seen_library = false;
  std::string app;
  std::string library_b64;
  std::string config_b64;
  size_t pos = 0;
  while (pos <= bytes.size()) {
    size_t nl = bytes.find('\n', pos);
    if (nl == std::string::npos) nl = bytes.size();
    std::string line = bytes.substr(pos, nl - pos);
    pos = nl + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!seen_header) {
      if (line != kPackageHeader) {
        if (err != nullptr) *err = L"not a FluxPhrase full backup file";
        return false;
      }
      seen_header = true;
      continue;
    }
    if (line.rfind("app: ", 0) == 0) {
      app = line.substr(5);
    } else if (line.rfind("library: ", 0) == 0) {
      library_b64 = line.substr(9);
      seen_library = true;
    } else if (line.rfind("config: ", 0) == 0) {
      config_b64 = line.substr(8);
    }
    // 其它行：忽略（向前兼容：以后加字段不会让老包失效）。
  }
  if (!seen_library) {
    if (err != nullptr) *err = L"migration package: library payload missing";
    return false;
  }
  std::string library_bytes;
  if (!Base64Decode(library_b64, &library_bytes)) {
    if (err != nullptr) *err = L"migration package: library payload is corrupted";
    return false;
  }
  std::string config_bytes;
  if (!config_b64.empty() && !Base64Decode(config_b64, &config_bytes)) {
    if (err != nullptr) *err = L"migration package: config payload is corrupted";
    return false;
  }
  // 短语库字节必须真的能解析成合法库：损坏的包不许进入导入流程。
  phrasecore::Library probe;
  std::wstring parse_err;
  if (!phrasecore::ParseLibraryBytes(library_bytes, &probe, &parse_err)) {
    if (err != nullptr) *err = L"migration package: library payload cannot be parsed";
    return false;
  }
  out->app_version = WideAscii(app);
  out->library_bytes = std::move(library_bytes);
  out->config_bytes = std::move(config_bytes);
  if (err != nullptr) err->clear();
  return true;
}

bool ParseMigrationPackageFile(const std::wstring& path, MigrationPackage* out,
                                std::wstring* err) {
  if (path.empty()) {
    if (err != nullptr) *err = L"路径为空";
    return false;
  }
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    if (err != nullptr) *err = L"无法打开所选文件";
    return false;
  }
  const std::string bytes((std::istreambuf_iterator<char>(f)),
                          std::istreambuf_iterator<char>());
  return ParseMigrationPackageBytes(bytes, out, err);
}

bool ExportMigrationPackage(const phrasecore::Library& lib, const std::string& config_bytes,
                            const std::wstring& app_version, const std::wstring& target,
                            bool backup_existing, std::wstring* err) {
  if (target.empty()) {
    if (err != nullptr) *err = L"ExportMigrationPackage: target path is empty";
    return false;
  }
  const std::string bytes = BuildMigrationPackageBytes(lib, config_bytes, app_version);
  if (bytes.empty()) {
    if (err != nullptr) *err = L"ExportMigrationPackage: failed to serialize the package";
    return false;
  }
  const DWORD attr = GetFileAttributesW(target.c_str());
  const bool exists =
      attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
  // 可选备份：备份失败即中止，目标字节不动。
  if (backup_existing && exists) {
    std::wstring berr;
    const std::wstring backup = BackupFile(target, &berr);
    if (backup.empty()) {
      if (err != nullptr) *err = L"ExportMigrationPackage: backup failed: " + berr;
      return false;
    }
  }
  // 原子写：临时文件 + MoveFileExW 替换；失败时旧字节不动、临时文件已删。
  if (!WriteFileAtomic(target, bytes, err)) return false;
  if (err != nullptr) err->clear();
  return true;
}

}  // namespace fluxmanager
