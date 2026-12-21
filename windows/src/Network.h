#pragma once
#include "Thumbnails.h"

namespace Network {
inline constexpr wchar_t root[] = L"\\\\";
std::wstring server(const std::wstring &path);
bool container(const std::wstring &path);
bool share(const std::wstring &path);
bool visibleShare(const std::wstring &name, DWORD type);
std::vector<std::wstring> ancestors(const std::wstring &path);
using Announce = std::function<void(const std::wstring &)>;
std::vector<Entry> list(const std::wstring &path, DWORD &error, const std::function<bool()> &cancelled,
                        const Announce &announce = {});
std::wstring driveLabel(const std::wstring &drive, bool fr);
} // namespace Network
