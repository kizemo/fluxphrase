#include "harness.h"
#include "testutil.h"
#include "phrasecore/Model.h"
#include "phrasecore/Utf8.h"
#include <fstream>
#include <ostream>
#include <streambuf>
#include <string>

static std::wstring WriteTemp(const std::wstring& name, const std::string& bytes) {
  std::wstring path = testutil::FixturePath(name);
  CHECK(testutil::WriteFileBytes(path, bytes));
  return path;
}
static void RemoveTemp(const std::wstring& path) { DeleteFileW(path.c_str()); }

TEST_CASE(model_phrase_crud) {
  phrasecore::Library lib;
  const int64_t cat_id = lib.AddCategory(L"问候", 0).id;
  const int64_t p1_id = lib.AddPhrase(L"你好", cat_id).id;
  const int64_t p2_id = lib.AddPhrase(L"早上好", cat_id).id;
  CHECK_EQ(lib.FindPhrase(p1_id)->sort, 1);
  CHECK_EQ(lib.FindPhrase(p2_id)->sort, 2);
  CHECK(lib.FindPhrase(p1_id)->create_time > 0);
  CHECK_EQ(lib.FindPhrase(p1_id)->create_time, lib.FindPhrase(p1_id)->update_time);
  CHECK(lib.UpdatePhrase(p1_id, L"您好", L"nh"));
  CHECK_EQ(lib.FindPhrase(p1_id)->content, L"您好");
  CHECK_EQ(lib.FindPhrase(p1_id)->code, L"nh");
  const int64_t cat2_id = lib.AddCategory(L"工作", 0).id;
  CHECK(lib.MovePhrase(p1_id, cat2_id));
  CHECK_EQ(lib.FindPhrase(p1_id)->category_id, cat2_id);
  CHECK_EQ(lib.FindPhrase(p1_id)->sort, 1);  // 新分类内重排
  CHECK(!lib.MovePhrase(p1_id, 999));         // 目标分类不存在
  CHECK(lib.DeletePhrase(p2_id));
  CHECK(lib.FindPhrase(p2_id) == nullptr);
  CHECK(!lib.DeletePhrase(p2_id));
}

TEST_CASE(model_category_crud_and_delete_fallback) {
  phrasecore::Library lib;
  const int64_t parent_id = lib.AddCategory(L"工作", 0).id;
  const int64_t child_id = lib.AddCategory(L"邮件", parent_id).id;
  const int64_t p_id = lib.AddPhrase(L"收到", child_id).id;
  CHECK(lib.RenameCategory(child_id, L"邮件回复"));
  CHECK_EQ(lib.FindCategory(child_id)->name, L"邮件回复");
  CHECK(lib.DeleteCategory(child_id));
  CHECK_EQ(lib.FindPhrase(p_id)->category_id, (int64_t)0);  // 成员短语归默认
  CHECK(lib.FindCategory(child_id) == nullptr);
  const int64_t child2_id = lib.AddCategory(L"会议", parent_id).id;
  CHECK(lib.DeleteCategory(parent_id));
  CHECK_EQ(lib.FindCategory(child2_id)->parent_id, (int64_t)0);  // 子分类提升顶级
  CHECK(!lib.DeleteCategory(0));  // 虚拟默认分类不可删
}

TEST_CASE(model_library_roundtrip_no_bom) {
  phrasecore::Library lib;
  const int64_t c1_id = lib.AddCategory(L"问候", 0).id;
  const int64_t c2_id = lib.AddCategory(L"寒暄", c1_id).id;
  lib.AddPhrase(L"你好", c1_id);
  lib.AddPhrase(L"久仰", c2_id);
  lib.AddPhrase(L"谢谢", 0);
  lib.phrases[0].code = L"nh";  // 非空 code 才有判别力（否则 code 断言恒真）
  std::wstring path = testutil::FixturePath(L"_tmp_lib_rt.yaml");
  CHECK(phrasecore::SaveLibrary(path, lib));
  std::string bytes = testutil::ReadFileBytes(path);
  CHECK(bytes.size() >= 3);
  CHECK(!((unsigned char)bytes[0] == 0xEF && (unsigned char)bytes[1] == 0xBB &&
          (unsigned char)bytes[2] == 0xBF));  // 无 BOM
  CHECK(bytes.find("version: 1") != std::string::npos);
  phrasecore::Library back;
  CHECK(phrasecore::LoadLibrary(path, back));
  CHECK_EQ(back.categories.size(), lib.categories.size());
  CHECK_EQ(back.phrases.size(), lib.phrases.size());
  CHECK_EQ(back.next_id, lib.next_id);
  for (size_t i = 0; i < lib.phrases.size(); ++i) {
    CHECK_EQ(back.phrases[i].id, lib.phrases[i].id);
    CHECK_EQ(back.phrases[i].content, lib.phrases[i].content);
    CHECK_EQ(back.phrases[i].category_id, lib.phrases[i].category_id);
    CHECK_EQ(back.phrases[i].sort, lib.phrases[i].sort);
    CHECK_EQ(back.phrases[i].create_time, lib.phrases[i].create_time);
    CHECK_EQ(back.phrases[i].code, lib.phrases[i].code);
    CHECK_EQ(back.phrases[i].update_time, lib.phrases[i].update_time);
  }
  CHECK_EQ(back.categories[1].parent_id, c1_id);
  RemoveTemp(path);
}

TEST_CASE(model_load_defaults_and_skip_no_content) {
  std::wstring path = WriteTemp(L"_tmp_lib_min.yaml",
      u8"version: 1\nphrases:\n  - content: \"你好\"\n  - id: 9\n");
  phrasecore::Library lib;
  CHECK(phrasecore::LoadLibrary(path, lib));
  CHECK_EQ(lib.phrases.size(), (size_t)1);  // 缺 content 的条目跳过
  CHECK_EQ(lib.phrases[0].content, L"你好");
  CHECK_EQ(lib.phrases[0].category_id, (int64_t)0);
  CHECK_EQ(lib.phrases[0].sort, 0);
  CHECK_EQ(lib.next_id, (int64_t)1);
  RemoveTemp(path);
}

TEST_CASE(model_load_next_id_repair) {
  std::wstring path = WriteTemp(L"_tmp_lib_nid.yaml",
      "version: 1\nnext_id: 1\nphrases:\n  - id: 7\n    content: \"x\"\n");
  phrasecore::Library lib;
  CHECK(phrasecore::LoadLibrary(path, lib));
  CHECK_EQ(lib.next_id, (int64_t)8);  // next_id <= max_id 时修正
  RemoveTemp(path);
}

TEST_CASE(model_load_version_mismatch_false) {
  std::wstring path = WriteTemp(L"_tmp_lib_ver.yaml", "version: 2\n");
  phrasecore::Library lib;
  CHECK(!phrasecore::LoadLibrary(path, lib));
  RemoveTemp(path);
  // 清理备份
  WIN32_FIND_DATAW fd;
  std::wstring pattern = path + L".corrupt-*";
  HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
  if (h != INVALID_HANDLE_VALUE) {
    DeleteFileW(testutil::FixturePath(fd.cFileName).c_str());
    FindClose(h);
  }
}

TEST_CASE(model_load_corrupt_negative_and_backup) {
  std::wstring path = WriteTemp(L"_tmp_corrupt.yaml", "{{{ definitely not yaml");
  phrasecore::Library lib;
  CHECK(!phrasecore::LoadLibrary(path, lib));  // 坏样本必须判红（负对照）
  WIN32_FIND_DATAW fd;
  std::wstring pattern = path + L".corrupt-*";
  HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
  CHECK(h != INVALID_HANDLE_VALUE);  // 自动备份存在（§4.4 不静默丢数据）
  if (h != INVALID_HANDLE_VALUE) {
    DeleteFileW(testutil::FixturePath(fd.cFileName).c_str());
    FindClose(h);
  }
  RemoveTemp(path);
}

TEST_CASE(model_load_missing_file_false_no_backup) {
  std::wstring path = testutil::FixturePath(L"_tmp_lib_absent.yaml");
  phrasecore::Library lib;
  CHECK(!phrasecore::LoadLibrary(path, lib));
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((path + L".corrupt-*").c_str(), &fd);
  CHECK(h == INVALID_HANDLE_VALUE);  // 缺文件不产生备份
  if (h != INVALID_HANDLE_VALUE) FindClose(h);
}

namespace {
// 写成功、只在 flush(sync) 阶段失败的流缓冲：模拟"磁盘满/IO 错误发生在 flush 时"
struct FlushFailBuf : std::streambuf {
  int overflow(int c) override { return c; }  // 写阶段成功
  int sync() override { return -1; }          // flush 阶段失败
};
}  // namespace

TEST_CASE(model_save_flush_failure_detected) {
  FlushFailBuf buf;
  std::ostream os(&buf);
  os << "payload";
  CHECK(os.good());                        // 前置：写阶段没坏
  CHECK(!phrasecore::CommitStream(os));   // flush 失败必须被检出
}

TEST_CASE(model_commit_stream_closes_file_stream) {
  std::wstring path = testutil::FixturePath(L"_tmp_commit_close.yaml");
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  f << "payload";
  CHECK(phrasecore::CommitStream(f));
  CHECK(!f.is_open());  // 关闭分支确实执行；删掉 dynamic_cast 块即红
  RemoveTemp(path);
}
