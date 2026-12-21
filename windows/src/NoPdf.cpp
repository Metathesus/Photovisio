// Photovisio v0.1 does not link or load a PDF renderer.
#include "Pdf.h"
namespace Pdf {
int packLayout(int, bool) { return 0; }
bool isPdf(const std::wstring&) { return false; }
bool available() { return false; }
std::shared_ptr<Decoded> decode(const std::wstring&, UINT, const DecodeRequest&, int, bool) { return {}; }
std::vector<std::vector<int>> spreads(const std::wstring&, int) { return {}; }
bool needsPassword(const std::wstring&) { return false; }
void setPassword(const std::wstring&, const std::wstring&) {}
}
