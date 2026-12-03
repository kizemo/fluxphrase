#include "harness.h"
#include "testutil.h"
#include "phrasecore/FluxingCodec.h"
#include "phrasecore/Utf8.h"
#include <string>
#include <vector>

static std::wstring WriteTemp(const std::wstring& name, const std::string& bytes) {
  std::wstring path = testutil::FixturePath(name);
  CHECK(testutil::WriteFileBytes(path, bytes));
  return path;
}

static void RemoveTemp(const std::wstring& path) { DeleteFileW(path.c_str()); }

// Fluxing 保存格式：BOM + 每行 CRLF。
static std::string FluxingBytes(const std::vector<std::wstring>& lines) {
  std::string s = "\xEF\xBB\xBF";
  for (const auto& l : lines) {
    s += phrasecore::WideToUtf8(l);
    s += "\r\n";
  }
  return s;
}

TEST_CASE(codec_roundtrip_bytes_exact) {
  std::vector<phrasecore::FluxingPhrase> src = {
      {L"你好", L"问候"}, {L"谢谢", L""}};
  std::wstring path = testutil::FixturePath(L"_tmp_codec_rt.yaml");
  CHECK(phrasecore::SaveFluxingYaml(path, src));
  std::string expected = FluxingBytes({
      L"- category: \"问候\"", L"  text: \"你好\"", L"- text: \"谢谢\""});
  CHECK_EQ(testutil::ReadFileBytes(path), expected);  // 字节级：BOM+CRLF+引号形式
  std::vector<phrasecore::FluxingPhrase> back;
  CHECK(phrasecore::LoadFluxingYaml(path, back));
  CHECK_EQ(back.size(), (size_t)2);
  CHECK_EQ(back[0].text, L"你好");
  CHECK_EQ(back[0].category, L"问候");
  CHECK_EQ(back[1].text, L"谢谢");
  CHECK(back[1].category.empty());
  RemoveTemp(path);
}

TEST_CASE(codec_quirk_unknown_field_overwrites_text) {
  // PhrasesDialogIPC.cpp:443-446 兜底：未知行整行覆盖 cur.text
  std::wstring path = WriteTemp(L"_tmp_codec_g2.yaml",
      FluxingBytes({L"- text: \"你好\"", L"  id: 5"}));
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(phrasecore::LoadFluxingYaml(path, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"id: 5");  // 污染是 Fluxing 的真实行为，必须保留
  RemoveTemp(path);
}

TEST_CASE(codec_comment_and_blank_skipped) {
  std::wstring path = WriteTemp(L"_tmp_codec_cmt.yaml",
      FluxingBytes({L"- text: \"你好\"", L"  # note", L"", L"- text: \"再见\""}));
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(phrasecore::LoadFluxingYaml(path, out));
  CHECK_EQ(out.size(), (size_t)2);
  CHECK_EQ(out[0].text, L"你好");
  CHECK_EQ(out[1].text, L"再见");
  RemoveTemp(path);
}

TEST_CASE(codec_empty_file_returns_true) {
  std::wstring path = WriteTemp(L"_tmp_codec_empty.yaml", "");
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(phrasecore::LoadFluxingYaml(path, out));
  CHECK(out.empty());
  RemoveTemp(path);
}

TEST_CASE(codec_garbage_without_dash_returns_true_empty) {
  std::wstring path = WriteTemp(L"_tmp_codec_garbage.yaml",
      FluxingBytes({L"garbage"}));
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(phrasecore::LoadFluxingYaml(path, out));  // 无 "- " 行 ⇒ inPhrase 恒 false
  CHECK(out.empty());
  RemoveTemp(path);
}

TEST_CASE(codec_missing_file_returns_false) {
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(!phrasecore::LoadFluxingYaml(
      testutil::FixturePath(L"_tmp_codec_nonexistent.yaml"), out));
}

TEST_CASE(codec_save_missing_dir_returns_false) {
  std::vector<phrasecore::FluxingPhrase> src = {{L"你好", L""}};
  CHECK(!phrasecore::SaveFluxingYaml(
      testutil::FixturePath(L"_no_such_dir_\\x.yaml"), src));
}

TEST_CASE(codec_embedded_quotes_roundtrip) {
  // YamlUnquote 只剥一对外层引号，无转义处理 ⇒ 内嵌引号可稳定往返
  std::vector<phrasecore::FluxingPhrase> src = {{L"他说\"你好\"", L""}};
  std::wstring path = testutil::FixturePath(L"_tmp_codec_q.yaml");
  CHECK(phrasecore::SaveFluxingYaml(path, src));
  std::vector<phrasecore::FluxingPhrase> back;
  CHECK(phrasecore::LoadFluxingYaml(path, back));
  CHECK_EQ(back.size(), (size_t)1);
  CHECK_EQ(back[0].text, L"他说\"你好\"");
  RemoveTemp(path);
}

TEST_CASE(codec_single_quote_form) {
  std::wstring path = WriteTemp(L"_tmp_codec_sq.yaml",
      FluxingBytes({L"- text: '你好'"}));
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(phrasecore::LoadFluxingYaml(path, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"你好");
  RemoveTemp(path);
}

TEST_CASE(codec_save_skips_both_empty) {
  std::vector<phrasecore::FluxingPhrase> src = {{L"", L""}, {L"有效", L""}};
  std::wstring path = testutil::FixturePath(L"_tmp_codec_skip.yaml");
  CHECK(phrasecore::SaveFluxingYaml(path, src));
  CHECK_EQ(testutil::ReadFileBytes(path), FluxingBytes({L"- text: \"有效\""}));
  RemoveTemp(path);
}

TEST_CASE(codec_quoted_whitespace_preserved) {
  std::wstring path = WriteTemp(L"_tmp_codec_ws.yaml",
      FluxingBytes({L"- text: \" 你好 \""}));
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(phrasecore::LoadFluxingYaml(path, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L" 你好 ");  // 引号内首尾空白保留
  RemoveTemp(path);
}

TEST_CASE(codec_save_category_only_emits_empty_text) {
  // category 非空 + text 空：保存必须输出两行（含 text: ""）。
  // 判别删 FluxingCodec.cpp:124 的变异体（Task 2 deferred minor）。
  std::vector<phrasecore::FluxingPhrase> src = {{L"", L"问候"}};
  std::wstring path = testutil::FixturePath(L"_tmp_codec_catonly.yaml");
  CHECK(phrasecore::SaveFluxingYaml(path, src));
  CHECK_EQ(testutil::ReadFileBytes(path),
           FluxingBytes({L"- category: \"问候\"", L"  text: \"\""}));
  std::vector<phrasecore::FluxingPhrase> back;
  CHECK(phrasecore::LoadFluxingYaml(path, back));
  CHECK_EQ(back.size(), (size_t)1);
  CHECK(back[0].text.empty());
  CHECK_EQ(back[0].category, L"问候");
  RemoveTemp(path);
}
