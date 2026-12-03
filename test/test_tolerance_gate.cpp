#include "harness.h"
#include "testutil.h"
#include "phrasecore/FluxingCodec.h"
#include <cstdio>
#include <string>
#include <vector>

static std::wstring GateFixture(const std::wstring& name, const std::string& bytes) {
  std::wstring path = testutil::FixturePath(name);
  CHECK(testutil::WriteFileBytes(path, bytes));
  return path;
}
static void GateRemove(const std::wstring& path) { DeleteFileW(path.c_str()); }

TEST_CASE(tolerance_gate_superset_g1_to_g8) {
  using phrasecore::FluxingPhrase;
  std::vector<FluxingPhrase> out;

  // G1 基线：标准条目正常解析
  auto g1 = GateFixture(L"_tmp_gate_g1.yaml",
      "- category: \"\xE9\x97\xAE\xE5\x80\x99\"\r\n  text: \"\xE4\xBD\xA0\xE5\xA5\xBD\"\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g1, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"你好");
  CHECK_EQ(out[0].category, L"问候");
  GateRemove(g1);

  // G2 未知字段行 ⇒ 整行覆盖 text（污染）
  bool g2_polluted = false;
  auto g2 = GateFixture(L"_tmp_gate_g2.yaml",
      "- text: \"\xE4\xBD\xA0\xE5\xA5\xBD\"\r\n  id: 5\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g2, out));
  CHECK_EQ(out.size(), (size_t)1);
  g2_polluted = (out[0].text == L"id: 5");
  CHECK(g2_polluted);
  GateRemove(g2);

  // G3 顶层扩展节 ⇒ 尾条目 text 被最后一行覆盖（污染）
  bool g3_polluted = false;
  auto g3 = GateFixture(L"_tmp_gate_g3.yaml",
      "- text: \"\xE4\xBD\xA0\xE5\xA5\xBD\"\r\nfluxphrase:\r\n  version: 1\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g3, out));
  CHECK_EQ(out.size(), (size_t)1);
  g3_polluted = (out[0].text == L"version: 1");
  CHECK(g3_polluted);
  GateRemove(g3);

  // G4 扩展节内 "- " 行 ⇒ 幻影条目
  bool g4_phantom = false;
  auto g4 = GateFixture(L"_tmp_gate_g4.yaml",
      "- text: \"\xE4\xBD\xA0\xE5\xA5\xBD\"\r\nfluxphrase:\r\n  - name: x\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g4, out));
  CHECK_EQ(out.size(), (size_t)2);
  g4_phantom = (out[0].text == L"fluxphrase:" && out[1].text.empty() &&
                out[1].category.empty());
  CHECK(g4_phantom);
  GateRemove(g4);

  // G5 注释型扩展：加载容忍，保存必丢注释（有损）
  auto g5 = GateFixture(L"_tmp_gate_g5.yaml",
      "- text: \"\xE4\xBD\xA0\xE5\xA5\xBD\"\r\n  # fluxphrase: keep\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g5, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"你好");
  CHECK(phrasecore::SaveFluxingYaml(g5, out));
  std::string saved = testutil::ReadFileBytes(g5);
  CHECK(saved.find('#') == std::string::npos);  // 注释丢失
  CHECK(phrasecore::LoadFluxingYaml(g5, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"你好");
  GateRemove(g5);

  // G6 多行文本必坏：text 变成残片 line2"
  auto g6 = GateFixture(L"_tmp_gate_g6.yaml",
      "- text: \"line1\r\nline2\"\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g6, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"line2\"");
  GateRemove(g6);

  // G7: 引号内首尾空白保留（夹具断言 " 你好 " 的空白不动）
  // 内嵌引号的稳定往返由 test_fluxing_codec.cpp:95-105
  // (codec_embedded_quotes_roundtrip) 覆盖，本夹具不断言该行为。
  auto g7 = GateFixture(L"_tmp_gate_g7.yaml",
      "- text: \" \xE4\xBD\xA0\xE5\xA5\xBD \"\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g7, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L" 你好 ");
  GateRemove(g7);

  // G8 空文本条目：加载保留、保存跳过（不对称）
  auto g8 = GateFixture(L"_tmp_gate_g8.yaml", "- text: \"\"\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g8, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK(out[0].text.empty());
  CHECK(phrasecore::SaveFluxingYaml(g8, out));
  CHECK_EQ(testutil::ReadFileBytes(g8), std::string("\xEF\xBB\xBF"));  // 只剩 BOM
  CHECK(phrasecore::LoadFluxingYaml(g8, out));
  CHECK(out.empty());
  GateRemove(g8);

  // 判定（v2 §4.2）：G2/G3/G4 任一污染/幻影 ⇒ 超集不容忍
  bool tolerated = !(g2_polluted || g3_polluted || g4_phantom);
  std::printf("TOLERANCE_VERDICT: %s\n",
              tolerated ? "SUPERSET_TOLERATED" : "SUPERSET_NOT_TOLERATED");
  CHECK(!tolerated);  // 静态推断预期：不容忍。若失败说明 Fluxing 行为已变，阻塞重审。
}
