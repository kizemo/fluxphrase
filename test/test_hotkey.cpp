#include <string>

#include "fluxconfig/Hotkey.h"
#include "harness.h"

using fluxphrase::config::HotkeySpec;

TEST_CASE(hotkey_default_is_alt_period) {
  CHECK(std::wstring(fluxphrase::config::DefaultHotkeyText()) == L"Alt+.");
  HotkeySpec spec{};
  CHECK(fluxphrase::config::ParseHotkey(L"Alt+.", &spec));
  CHECK(spec.modifiers == fluxphrase::config::kModAlt);
  CHECK(spec.vk == 0xBEu);  // VK_OEM_PERIOD
}

TEST_CASE(hotkey_parses_modifier_combination) {
  HotkeySpec spec{};
  CHECK(fluxphrase::config::ParseHotkey(L"Ctrl+Shift+K", &spec));
  CHECK(spec.modifiers ==
        (fluxphrase::config::kModCtrl | fluxphrase::config::kModShift));
  CHECK(spec.vk == static_cast<unsigned int>('K'));
}

TEST_CASE(hotkey_round_trips_through_format) {
  const wchar_t* samples[] = {L"Alt+.", L"Ctrl+Shift+K", L"Ctrl+Alt+Delete",
                              L"Win+Space", L"Alt+F5", L"Ctrl+Alt+Shift+Delete"};
  for (const wchar_t* s : samples) {
    HotkeySpec spec{};
    CHECK(fluxphrase::config::ParseHotkey(s, &spec));
    CHECK(fluxphrase::config::FormatHotkey(spec) == s);
    // 二次往返：格式化结果再解析，修饰键与主键必须完全一致
    HotkeySpec again{};
    CHECK(fluxphrase::config::ParseHotkey(
        fluxphrase::config::FormatHotkey(spec).c_str(), &again));
    CHECK(again.modifiers == spec.modifiers);
    CHECK(again.vk == spec.vk);
  }
}

TEST_CASE(hotkey_format_normalizes_modifier_order) {
  // 修饰键顺序按 Ctrl+Alt+Shift+Win 归一化，非规范写法统一改写
  HotkeySpec spec{};
  CHECK(fluxphrase::config::ParseHotkey(L"Ctrl+Shift+Alt+Delete", &spec));
  CHECK(fluxphrase::config::FormatHotkey(spec) == L"Ctrl+Alt+Shift+Delete");
}

TEST_CASE(hotkey_rejects_invalid_text) {
  HotkeySpec spec{};
  CHECK(!fluxphrase::config::ParseHotkey(L"", &spec));
  CHECK(!fluxphrase::config::ParseHotkey(L"Ctrl", &spec));    // 缺主键
  CHECK(!fluxphrase::config::ParseHotkey(L"Ctrl+", &spec));    // 空主键
  CHECK(!fluxphrase::config::ParseHotkey(L"+K", &spec));       // 空修饰键
  CHECK(!fluxphrase::config::ParseHotkey(L"K", &spec));        // 无修饰键
  CHECK(!fluxphrase::config::ParseHotkey(L"Hyper+K", &spec));  // 未知修饰键
  CHECK(!fluxphrase::config::ParseHotkey(L"Ctrl+@", &spec));   // 未知主键
}

TEST_CASE(hotkey_key_is_case_insensitive) {
  HotkeySpec lower{};
  HotkeySpec upper{};
  CHECK(fluxphrase::config::ParseHotkey(L"alt+shift+f8", &lower));
  CHECK(fluxphrase::config::ParseHotkey(L"Alt+Shift+F8", &upper));
  CHECK(lower.modifiers == upper.modifiers);
  CHECK(lower.vk == upper.vk);
  CHECK(lower.vk == 0x77u);  // VK_F8
}

TEST_CASE(hotkey_format_rejects_unsupported_key) {
  HotkeySpec spec{};
  spec.modifiers = fluxphrase::config::kModAlt;
  spec.vk = 0xFFFFu;  // 未知虚拟键
  CHECK(fluxphrase::config::FormatHotkey(spec).empty());
}
