#pragma once
#include <string>
#include <vector>

namespace phrasecore {

// 镜像 fluxing::PipePhrase（rime_claude include\FluxingPipeProtocol.h:61-64）。
struct FluxingPhrase {
  std::wstring text;
  std::wstring category;  // 空 = 无分类
};

// 逐字移植 Fluxing LoadPhrasesFromYaml（PhrasesDialogIPC.cpp:383-452）。
// 兼容 = 含 quirk 的逐行为一致；不得修改逻辑。
bool LoadFluxingYaml(const std::wstring& path, std::vector<FluxingPhrase>& out);

// 逐字移植 Fluxing SavePhrasesToYaml（PhrasesDialogIPC.cpp:454-486）。
bool SaveFluxingYaml(const std::wstring& path, const std::vector<FluxingPhrase>& phrases);

}  // namespace phrasecore