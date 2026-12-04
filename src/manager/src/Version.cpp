#include "fluxmanager/Version.h"

namespace fluxmanager {

std::wstring FormatVersion() { return L"FluxPhrase " + std::wstring(kVersion); }

}  // namespace fluxmanager
