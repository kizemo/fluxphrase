#include "fluxmanager/AtomicFile.h"

// 仅用 kernel32 的文件 API：CreateFileW / WriteFile / FlushFileBuffers /
// MoveFileExW / CopyFileW / DeleteFileW / GetCurrentProcessId / GetLocalTime。
// 不引入任何 UI API（user32 / comctl32 / shell32）。
#include <windows.h>

#include <sstream>
#include <string>

namespace fluxmanager {
namespace {

void SetErr(std::wstring* err, const std::wstring& text) {
  if (err) *err = text;
}

std::wstring DescribeWin32(DWORD code) {
  wchar_t* buffer = nullptr;
  const DWORD len = FormatMessageW(
      FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
          FORMAT_MESSAGE_IGNORE_INSERTS,
      nullptr, code, 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
  std::wstring text;
  if (len != 0 && buffer != nullptr) {
    text.assign(buffer, len);
    while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n'))
      text.pop_back();
  }
  if (buffer != nullptr) LocalFree(buffer);
  if (text.empty()) text = L"unknown win32 error";
  return text;
}

void SetWin32Err(std::wstring* err, const wchar_t* what, DWORD code) {
  SetErr(err, std::wstring(what) + L" (win32=" + std::to_wstring(code) +
                L"): " + DescribeWin32(code));
}

// 左侧补零的数字（不依赖 printf 家族，避免窄字符/编码差异）。
std::wstring Pad(int value, int width) {
  std::wstring s = std::to_wstring(value);
  while (s.size() < static_cast<std::size_t>(width))
    s.insert(s.begin(), L'0');
  return s;
}

}  // namespace

bool WriteFileAtomic(const std::wstring& path, const std::string& bytes,
                     std::wstring* err) {
  if (path.empty()) {
    SetErr(err, L"path is empty");
    return false;
  }

  const DWORD pid = GetCurrentProcessId();
  std::wstring temp_path;
  HANDLE handle = INVALID_HANDLE_VALUE;
  for (int attempt = 0; attempt < 10; ++attempt) {
    temp_path = path + L".tmp-" + std::to_wstring(pid);
    if (attempt > 0) temp_path += L"-" + std::to_wstring(attempt);
    handle = CreateFileW(temp_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle != INVALID_HANDLE_VALUE) break;
    const DWORD code = GetLastError();
    if (code != ERROR_FILE_EXISTS && code != ERROR_ALREADY_EXISTS) {
      SetWin32Err(err, L"cannot create temp file", code);
      return false;
    }
  }
  if (handle == INVALID_HANDLE_VALUE) {
    SetErr(err, L"cannot create temp file after 10 attempts");
    return false;
  }

  bool ok = true;
  DWORD fail_code = 0;
  const char* data = bytes.data();
  std::size_t remaining = bytes.size();
  while (remaining > 0) {
    const DWORD chunk = remaining > 0x40000000u
                            ? 0x40000000u
                            : static_cast<DWORD>(remaining);
    DWORD written = 0;
    if (!WriteFile(handle, data, chunk, &written, nullptr) || written == 0) {
      fail_code = GetLastError();
      ok = false;
      break;
    }
    data += written;
    remaining -= written;
  }
  if (ok && !FlushFileBuffers(handle)) {
    fail_code = GetLastError();
    ok = false;
  }
  CloseHandle(handle);
  if (!ok) {
    DeleteFileW(temp_path.c_str());
    SetWin32Err(err, L"write temp file failed", fail_code);
    return false;
  }

  // 原子替换：目标若被别处独占（无 FILE_SHARE_DELETE）此处必然失败，
  // 此时旧文件字节保持不变，临时文件被清理。
  if (!MoveFileExW(temp_path.c_str(), path.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    const DWORD code = GetLastError();
    DeleteFileW(temp_path.c_str());
    SetWin32Err(err, L"atomic replace failed", code);
    return false;
  }
  return true;
}

bool SaveLibraryAtomic(const std::wstring& path, const phrasecore::Library& lib,
                        std::wstring* err) {
  std::ostringstream buffer;
  if (!phrasecore::WriteLibraryYaml(buffer, lib)) {
    SetErr(err, L"serialize library failed");
    return false;
  }
  if (!phrasecore::CommitStream(buffer)) {
    SetErr(err, L"commit serialized library failed");
    return false;
  }
  return WriteFileAtomic(path, buffer.str(), err);
}

std::wstring TimestampSuffix(const std::wstring& base_path, int collision_index) {
  SYSTEMTIME st;
  GetLocalTime(&st);
  const std::wstring stamp = Pad(static_cast<int>(st.wYear), 4) +
                             Pad(static_cast<int>(st.wMonth), 2) +
                             Pad(static_cast<int>(st.wDay), 2) + L"-" +
                             Pad(static_cast<int>(st.wHour), 2) +
                             Pad(static_cast<int>(st.wMinute), 2) +
                             Pad(static_cast<int>(st.wSecond), 2);
  std::wstring result = base_path + L".bak-" + stamp;
  if (collision_index > 0)
    result += L"-" + std::to_wstring(collision_index);
  return result;
}

std::wstring BackupFile(const std::wstring& path, std::wstring* err) {
  if (path.empty()) {
    SetErr(err, L"path is empty");
    return std::wstring();
  }
  for (int index = 0; index < 1000; ++index) {
    const std::wstring candidate = TimestampSuffix(path, index);
    // bFailIfExists = TRUE：同名即失败，绝不覆盖已有备份。
    if (CopyFileW(path.c_str(), candidate.c_str(), TRUE)) {
      SetErr(err, L"");
      return candidate;
    }
    const DWORD code = GetLastError();
    if (code == ERROR_FILE_EXISTS || code == ERROR_ALREADY_EXISTS) continue;
    SetWin32Err(err, L"backup copy failed", code);
    return std::wstring();
  }
  SetErr(err, L"backup copy failed after 1000 name attempts");
  return std::wstring();
}

}  // namespace fluxmanager
