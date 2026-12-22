#include "ExifTool.h"
#include "Common.h"
#include "Language.h"
#include "Settings.h"
#include <shellapi.h>
#include <shlwapi.h>
#include <algorithm>
#include <thread>

namespace ExifTool {
using namespace std;
namespace {
constexpr wchar_t section[] = L"ExifTool";

bool validExe(const wstring &exe) {
    return !exe.empty() && !PathIsRelativeW(exe.c_str()) && exe.find_first_of(L"\"\r\n") == exe.npos &&
           !_wcsicmp(PathFindExtensionW(exe.c_str()), L".exe") && PathFileExistsW(exe.c_str()) &&
           !PathIsDirectoryW(exe.c_str());
}
wstring detect() {
    wchar_t path[32768]{};
    if (GetWindowsDirectoryW(path, MAX_PATH)) {
        auto exe = wstring(path) + L"\\exiftool.exe";
        if (validExe(exe)) return exe;
    }
    DWORD size = GetModuleFileNameW(nullptr, path, DWORD(std::size(path)));
    if (size && size < MAX_PATH) {
        PathRemoveFileSpecW(path);
        auto exe = wstring(path) + L"\\exiftool.exe";
        if (validExe(exe)) return exe;
    }
    wchar_t env[32768]{};
    DWORD n = GetEnvironmentVariableW(L"PATH", env, DWORD(std::size(env)));
    if (n && n < std::size(env)) {
        wstring paths(env);
        size_t start = 0;
        while (start < paths.size()) {
            auto end = paths.find(L';', start);
            auto folder = paths.substr(start, end - start);
            if (folder.size() >= 3 && folder[1] == L':' && folder[2] == L'\\' && folder.find(L'%') == folder.npos) {
                auto exe = folder + L"\\exiftool.exe";
                if (validExe(exe)) return exe;
            }
            if (end == paths.npos) break;
            start = end + 1;
        }
    }
    return {};
}

wstring argsFor(const wstring &source) {
    // Parse Windows quoting once, then use an ExifTool argument file (one argument per line).
    // No shell interprets "<", ">", "%", "&" or the selected paths.
    if (source.empty() || source.find_first_of(L"\r\n") != source.npos) return {};
    bool quoted = false;
    size_t escapes = 0;
    for (auto c : source) {
        if (c == L'"' && escapes % 2 == 0) quoted = !quoted;
        escapes = c == L'\\' ? escapes + 1 : 0;
    }
    if (quoted) return {};
    int count = 0;
    auto args = CommandLineToArgvW((L"exiftool " + source).c_str(), &count);
    if (!args) return {};
    wstring lines;
    for (int i = 1; i < count; ++i) {
        wstring value(args[i]);
        if (i == 1 && !value.starts_with(L'-') && value.find_first_of(L"<=") != value.npos) value.insert(0, 1, L'-');
        auto key = lowercase(value);
        if ((i == 1 && !value.starts_with(L'-')) || value.empty() || value == L"-" || value == L"--" || key == L"-@" ||
            key == L"-stay_open" || key == L"-config" || key.starts_with(L"-execute") || key == L"-common_args" ||
            key == L"-k" || value.starts_with(L'#')) {
            lines.clear();
            break;
        }
        lines += value + L"\n";
    }
    LocalFree(args);
    return lines;
}
struct Handle {
    HANDLE value{};
    ~Handle() { close(); }
    void close() {
        if (value) CloseHandle(exchange(value, nullptr));
    }
};
Result failure(DWORD code = GetLastError()) {
    return {code ? code : 1,
            wstring(tr(L"Impossible de lancer ExifTool. Erreur Windows ", L"Cannot start ExifTool. Windows error ")) +
                to_wstring(code)};
}
} // namespace

bool Config::available() const { return validExe(exe); }
Config load() { return load(dataFile(L"ExifTool.ini")); }

Config load(const wstring &ini) {
    Config c;
    wstring data(32768, 0);
    DWORD n = ini.empty() ? 0 : GetPrivateProfileSectionW(section, data.data(), DWORD(data.size()), ini.c_str());
    if (!n) {
        c.commands = {{tr(L"Renommer selon la date de prise de vue", L"Rename by capture date"),
                       L"-filename<DateTimeOriginal -d \"%Y%m%d_%H%M%S%%-c.%%e\""},
                      {tr(L"Appliquer les dates du nom de fichier", L"Set dates from filename"),
                       L"-filecreatedate<filename -filemodifydate<filename -createdate<filename -modifydate<filename "
                       L"-datetimeoriginal<filename -trackcreatedate<filename -trackmodifydate<filename"}};
    }
    for (size_t pos = 0; pos < n;) {
        wstring row(data.c_str() + pos);
        pos += row.size() + 1;
        if (row.starts_with(L"Exe=")) c.exe = row.substr(4);
        if (!row.starts_with(L"Command")) continue;
        auto eq = row.find(L'='), bar = row.find(L'|');
        if (eq < bar && bar != row.npos) c.commands.push_back({row.substr(eq + 1, bar - eq - 1), row.substr(bar + 1)});
    }
    if (c.exe.empty()) {
        static const wstring automatic = detect();
        c.exe = automatic;
    }
    return c;
}

bool save(const wstring &ini, const Config &c) {
    if (ini.empty() || (!c.exe.empty() && !validExe(c.exe))) return false;
    wstring data = L"Exe=" + c.exe;
    data += L'\0';
    int i = 0;
    for (auto &cmd : c.commands) {
        if (cmd.name.empty() || cmd.name.find_first_of(L"|\t\r\n") != cmd.name.npos || argsFor(cmd.args).empty())
            return false;
        data += L"Command" + to_wstring(++i) + L"=" + cmd.name + L"|" + cmd.args;
        data += L'\0';
    }
    return data.size() < 32766 && ensureUnicodeIni(ini) &&
           WritePrivateProfileSectionW(section, data.c_str(), ini.c_str());
}

Result run(const wstring &exe, const wstring &arguments, const vector<wstring> &files) {
    if (!validExe(exe))
        return {1, tr(L"Indiquez le chemin d’exiftool.exe dans les réglages.", L"Choose exiftool.exe in settings.")};
    wstring lines = argsFor(arguments);
    if (lines.empty() || files.empty()) return {1, tr(L"Arguments non valides.", L"Invalid arguments.")};
    for (auto &path : files) {
        DWORD flags = GetFileAttributesW(path.c_str());
        if (PathIsRelativeW(path.c_str()) || path.find_first_of(L"\r\n") != path.npos ||
            flags == INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_DIRECTORY))
            return {1, wstring(tr(L"Fichier indisponible : ", L"File unavailable: ")) + path};
    }
    lines += L"--\n";
    for (auto &path : files)
        lines += path + L"\n";
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, lines.data(), int(lines.size()), nullptr, 0, nullptr,
                                nullptr);
    if (!n) return failure();
    string input(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, lines.data(), int(lines.size()), input.data(), n, nullptr, nullptr);

    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    Handle reader, writer, childIn, childOut;
    if (!CreatePipe(&childIn.value, &writer.value, &sa, 0) || !CreatePipe(&reader.value, &childOut.value, &sa, 0) ||
        !SetHandleInformation(reader.value, HANDLE_FLAG_INHERIT, 0) ||
        !SetHandleInformation(writer.value, HANDLE_FLAG_INHERIT, 0))
        return failure();
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = childIn.value;
    si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = childOut.value;
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    vector<BYTE> buffer(size);
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
    if (!InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size)) return failure();
    HANDLE handles[] = {childIn.value, childOut.value};
    PROCESS_INFORMATION process{};
    wstring cmd = L"\"" + exe + L"\" -config \"\" -charset filename=UTF8 -@ -";
    bool ok =
        UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof(handles),
                                  nullptr, nullptr) &&
        CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT,
                       nullptr, nullptr, &si.StartupInfo, &process);
    DWORD error = GetLastError();
    DeleteProcThreadAttributeList(si.lpAttributeList);
    if (!ok) return failure(error);
    Handle child{process.hProcess};
    CloseHandle(process.hThread);
    childIn.close();
    childOut.close();
    // Drain both streams concurrently so large selections and metadata never block each other.
    bool complete = false;
    jthread feed([&] {
        size_t pos = 0;
        while (pos < input.size()) {
            DWORD sent = 0;
            if (!WriteFile(writer.value, input.data() + pos, DWORD(input.size() - pos), &sent, nullptr) || !sent) break;
            pos += sent;
        }
        complete = pos == input.size();
        writer.close();
    });
    string output;
    char block[8192];
    DWORD read = 0;
    constexpr size_t limit = 4 * 1024 * 1024;
    while (ReadFile(reader.value, block, sizeof(block), &read, nullptr) && read)
        if (output.size() < limit) output.append(block, read);
    feed.join();
    WaitForSingleObject(child.value, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(child.value, &code);
    int chars = MultiByteToWideChar(CP_UTF8, 0, output.data(), int(output.size()), nullptr, 0);
    wstring text(chars, 0);
    MultiByteToWideChar(CP_UTF8, 0, output.data(), int(output.size()), text.data(), chars);
    if (!complete) {
        code = 1;
        text += tr(L"\nEnvoi incomplet.", L"\nIncomplete input.");
    }
    if (output.size() >= limit) text += tr(L"\nAffichage tronqué.", L"\nOutput truncated.");
    return {code, move(text)};
}
} // namespace ExifTool
