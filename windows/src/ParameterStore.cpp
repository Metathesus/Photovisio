#include "ParameterStore.h"

#include "Common.h"
#include "Settings.h"

#include <cwchar>
#include <algorithm>

namespace ParameterStore {

namespace {

constexpr wchar_t kSection[] = L"Parameters";

/// INI keys can't contain '=' (or start with ';' or '['), which file names can.
std::wstring keyFor(const std::wstring& path) {
    std::wstring key;
    for (wchar_t c : lowercase(path)) {
        if (c == L'=') key += L"%3D";
        else if (c == L'%') key += L"%25";
        else key += c;
    }
    return key;
}

}  // namespace

std::wstring location() { return dataFile(L"Parameters.ini"); }

std::optional<Adjustments> load(const std::wstring& path, const std::wstring& ini) {
    if (ini.empty()) return std::nullopt;
    wchar_t value[256] = L"";
    if (!GetPrivateProfileStringW(kSection, keyFor(path).c_str(), L"", value, 256, ini.c_str())) return std::nullopt;
    Adjustments a;
    int autoCorrect = 0;
    if (swscanf_s(value, L"%f %f %f %f %f %f %f %f %d", &a.brightness, &a.contrast, &a.saturation, &a.gamma, &a.sharpen,
                  &a.cyanRed, &a.magentaGreen, &a.yellowBlue, &autoCorrect) != 9) {
        return std::nullopt;
    }
    a.autoCorrect = autoCorrect != 0;
    return a;
}

bool save(const std::wstring& path, const Adjustments& a, const std::wstring& ini) {
    if (ini.empty() || !ensureUnicodeIni(ini)) return false;
    wchar_t value[256];
    swprintf(value, 256, L"%.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %d", a.brightness, a.contrast, a.saturation, a.gamma,
             a.sharpen, a.cyanRed, a.magentaGreen, a.yellowBlue, a.autoCorrect ? 1 : 0);
    return WritePrivateProfileStringW(kSection, keyFor(path).c_str(), value, ini.c_str()) != FALSE;
}

bool clear(const std::wstring& path, const std::wstring& ini) {
    return !ini.empty() && WritePrivateProfileStringW(kSection, keyFor(path).c_str(), nullptr, ini.c_str());
}

std::vector<std::wstring> paths(const std::wstring& ini) {
    if (ini.empty()) return {};
    std::vector<wchar_t> keys(4096);
    while (GetPrivateProfileStringW(kSection,nullptr,L"",keys.data(),DWORD(keys.size()),ini.c_str()) == keys.size()-2)
        keys.resize(keys.size()*2);
    std::vector<std::wstring> result;
    for (auto k=keys.data(); *k; k+=wcslen(k)+1) {
        std::wstring name;
        for (auto c=k; *c; ++c) {
            if (!wcsncmp(c,L"%25",3)) { name+=L'%'; c+=2; }
            else if (!wcsncmp(c,L"%3D",3)) { name+=L'='; c+=2; }
            else name+=*c;
        }
        result.push_back(std::move(name));
    }
    std::sort(result.begin(),result.end());
    return result;
}

bool missingLocalFile(const std::wstring& path) {
    // Skip UNC paths, mapped shares, removable drives and directory junctions.
    if (path.size()<4 || path[1]!=L':' || path[2]!=L'\\' ||
        GetDriveTypeW(path.substr(0,3).c_str())!=DRIVE_FIXED) return false;
    for (auto pos=path.find(L'\\',3); pos!=std::wstring::npos; pos=path.find(L'\\',pos+1)) {
        auto attr=GetFileAttributesW(path.substr(0,pos).c_str());
        if (attr==INVALID_FILE_ATTRIBUTES) {
            auto error=GetLastError();
            return error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND;
        }
        if (attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE)) return false;
    }
    if (GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES) return false;
    return GetLastError()==ERROR_FILE_NOT_FOUND;
}

}  // namespace ParameterStore
