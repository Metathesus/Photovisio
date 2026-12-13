#include "Updater.h"

#include "Common.h"
#include "Version.h"

#include <bcrypt.h>
#include <shellapi.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

namespace Updater {

namespace {

std::wstring widen(const std::string& text) {
    if (text.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), length);
    return wide;
}

fs::path exeFolder() {
    wchar_t path[MAX_PATH * 4];
    const DWORD length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    return fs::path(std::wstring(path, length)).parent_path();
}

/// %LOCALAPPDATA%\Glance\updates: downloads and their unpacked files, until the next start.
fs::path updatesFolder() {
    wchar_t local[MAX_PATH * 4];
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", local, static_cast<DWORD>(std::size(local)));
    if (!length || length >= std::size(local)) return {};
    return fs::path(std::wstring(local, length)) / L"Glance" / L"updates";
}

fs::path systemTool(const wchar_t* name) {
    wchar_t folder[MAX_PATH];
    GetSystemDirectoryW(folder, MAX_PATH);
    return fs::path(folder) / name;
}

/// Runs one of Windows' own tools (curl.exe, tar.exe) with no window, and waits for it.
DWORD run(const fs::path& tool, const std::wstring& arguments) {
    std::wstring command = L"\"" + tool.wstring() + L"\" " + arguments;
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(tool.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup,
                        &process)) {
        return 0xFFFFFFFF;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code;
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

std::wstring inQuotes(const fs::path& path) { return L"\"" + path.wstring() + L"\""; }

/// curl.exe, quietly but with its errors, following GitHub's redirects to the download servers.
DWORD curl(const std::wstring& url, const fs::path& output, const fs::path& errors, int seconds, bool failOnHttpError) {
    std::wstring arguments = L"-sS -L --max-time " + std::to_wstring(seconds) + (failOnHttpError ? L" --fail" : L"") +
                             L" -H \"Accept: application/vnd.github+json\" -H \"User-Agent: Glance/" +
                             widen(GLANCE_VERSION_TEXT) + L"\" -o " + inQuotes(output) + L" --stderr " + inQuotes(errors) +
                             L" \"" + url + L"\"";
    return run(systemTool(L"curl.exe"), arguments);
}

std::wstring curlError(const fs::path& errors) {
    std::string text = readFile(errors);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    return text.empty() ? L"the connection failed" : widen(text);
}

/// The file's SHA-256, as 64 lowercase hex digits (empty if it can't be read).
std::string sha256(const fs::path& path) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return {};
    std::string result;
    if (BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
        std::ifstream in(path, std::ios::binary);
        std::vector<char> buffer(1 << 20);
        bool ok = static_cast<bool>(in);
        while (ok && in) {
            in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
            const auto got = in.gcount();
            if (got > 0) ok = BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer.data()), static_cast<ULONG>(got), 0) == 0;
        }
        unsigned char digest[32];
        if (ok && BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0) {
            static const char hex[] = "0123456789abcdef";
            for (unsigned char byte : digest) {
                result += hex[byte >> 4];
                result += hex[byte & 15];
            }
        }
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(algorithm, 0);
    return result;
}

/// Copies every file from `from` into `to`. A file in use (the running Glance.exe, a loaded DLL)
/// can't be replaced but can be renamed: it becomes *.old, deleted at the next start.
bool copyInto(const fs::path& from, const fs::path& to, std::wstring& error) {
    std::error_code ec;
    for (const auto& entry : fs::recursive_directory_iterator(from, ec)) {
        const fs::path target = to / fs::relative(entry.path(), from, ec);
        if (entry.is_directory()) {
            fs::create_directories(target, ec);
            continue;
        }
        if (fs::exists(target) && !fs::remove(target, ec)) {
            fs::path old = target;
            old += L".old";
            for (int n = 2; fs::exists(old) && !fs::remove(old, ec); ++n) {
                old = target;
                old += L"." + std::to_wstring(n) + L".old";
            }
            if (!MoveFileExW(target.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                error = L"Couldn't replace " + target.filename().wstring() + L".";
                return false;
            }
        }
        if (!fs::copy_file(entry.path(), target, fs::copy_options::overwrite_existing, ec)) {
            error = L"Couldn't copy " + target.filename().wstring() + L".";
            return false;
        }
    }
    if (ec) {
        error = L"Couldn't read the update's files.";
        return false;
    }
    return true;
}

bool folderWritable(const fs::path& folder) {
    const fs::path probe = folder / L"Glance.update-test";
    HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    CloseHandle(file);
    return true;
}

void writeConsoleOrBox(const std::wstring& text, bool error) {
    // Redirected ("Glance update > result.txt", or a script reading it): the sentence, in UTF-8.
    HANDLE redirected = GetStdHandle(STD_OUTPUT_HANDLE);
    const DWORD type = redirected && redirected != INVALID_HANDLE_VALUE ? GetFileType(redirected) : FILE_TYPE_UNKNOWN;
    if (type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE) {
        const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
        std::string utf8(static_cast<size_t>(size), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), utf8.data(), size, nullptr, nullptr);
        utf8 += "\r\n";
        DWORD written = 0;
        WriteFile(redirected, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
        return;
    }
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        HANDLE out = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (out != INVALID_HANDLE_VALUE) {
            const std::wstring line = L"\r\n" + text + L"\r\n";
            DWORD written = 0;
            WriteConsoleW(out, line.c_str(), static_cast<DWORD>(line.size()), &written, nullptr);
            CloseHandle(out);
            return;
        }
    }
    MessageBoxW(nullptr, text.c_str(), L"Glance", MB_OK | (error ? MB_ICONWARNING : MB_ICONINFORMATION));
}

}  // namespace

std::string currentVersion() { return GLANCE_VERSION_TEXT; }

UpdateCheck::Result check() {
    UpdateCheck::Result result;
    const fs::path folder = updatesFolder();
    std::error_code ec;
    if (folder.empty() || (fs::create_directories(folder, ec), !fs::is_directory(folder))) {
        result.message = "Glance's update folder couldn't be made.";
        return result;
    }
    const fs::path answer = folder / L"releases.json", errors = folder / L"curl-errors.txt";
    fs::remove(answer, ec);
    // GLANCE_UPDATE_FEED: another address for the releases list, for testing (a file:/// URL works).
    wchar_t feed[2048];
    const DWORD length = GetEnvironmentVariableW(L"GLANCE_UPDATE_FEED", feed, static_cast<DWORD>(std::size(feed)));
    const std::wstring url = length && length < std::size(feed) ? std::wstring(feed, length) : widen(UpdateCheck::kReleasesUrl);
    trace("update check: asking GitHub");
    if (curl(url, answer, errors, 30, false) != 0) {
        const std::wstring why = curlError(errors);
        result.message.clear();
        const int size = WideCharToMultiByte(CP_UTF8, 0, why.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string utf8(static_cast<size_t>(size > 0 ? size - 1 : 0), '\0');
        WideCharToMultiByte(CP_UTF8, 0, why.c_str(), -1, utf8.data(), size, nullptr, nullptr);
        result.message = "Couldn't reach GitHub: " + utf8;
        return result;
    }
    result = UpdateCheck::pick(readFile(answer), currentVersion());
    fs::remove(answer, ec);
    fs::remove(errors, ec);
    return result;
}

std::wstring describe(const UpdateCheck::Result& result) {
    switch (result.kind) {
    case UpdateCheck::Result::Newest: return L"You have the newest build (" + widen(result.tag) + L").";
    case UpdateCheck::Result::Available: return widen(result.tag) + L" is available.";
    default: return widen(result.message);
    }
}

bool install(const UpdateCheck::Result& release, const std::function<void(const std::wstring&)>& progress,
             std::wstring& error) {
    const std::wstring tag = widen(release.tag);
    const fs::path work = updatesFolder() / tag;
    std::error_code ec;
    fs::remove_all(work, ec);
    if (!fs::create_directories(work, ec)) {
        error = L"Glance's update folder couldn't be made.";
        return false;
    }
    const fs::path zip = work / widen(UpdateCheck::windowsAsset(release.tag));
    const fs::path errors = work / L"curl-errors.txt";

    progress(L"Downloading " + tag + L"...");
    if (curl(widen(release.url), zip, errors, 900, true) != 0) {
        error = L"The download failed: " + curlError(errors);
        fs::remove_all(work, ec);
        return false;
    }

    progress(L"Checking the download...");
    const std::string actual = sha256(zip);
    if (actual.empty() || actual != release.sha256) {
        error = L"The download didn't match the SHA-256 GitHub published for it, so it was deleted and nothing was installed.";
        fs::remove_all(work, ec);
        return false;
    }

    progress(L"Unpacking...");
    if (run(systemTool(L"tar.exe"), L"-xf " + inQuotes(zip) + L" -C " + inQuotes(work)) != 0 ||
        !fs::exists(work / L"Glance" / L"Glance.exe")) {
        error = L"The download couldn't be unpacked.";
        fs::remove_all(work, ec);
        return false;
    }

    progress(L"Installing " + tag + L"...");
    const fs::path from = work / L"Glance", to = exeFolder();
    if (folderWritable(to)) return copyInto(from, to, error);

    // Glance's folder needs administrator rights (Program Files, say): the new Glance does the
    // copying, and Windows asks first.
    const std::wstring arguments = L"--apply-update " + inQuotes(from) + L" " + inQuotes(to);
    const fs::path helper = from / L"Glance.exe";
    SHELLEXECUTEINFOW elevate{sizeof(elevate)};
    elevate.fMask = SEE_MASK_NOCLOSEPROCESS;
    elevate.lpVerb = L"runas";
    elevate.lpFile = helper.c_str();
    elevate.lpParameters = arguments.c_str();
    elevate.nShow = SW_HIDE;
    if (!ShellExecuteExW(&elevate) || !elevate.hProcess) {
        error = GetLastError() == ERROR_CANCELLED ? L"The update was cancelled: Windows' administrator prompt was declined."
                                                  : L"The update couldn't ask Windows for administrator rights.";
        return false;
    }
    WaitForSingleObject(elevate.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(elevate.hProcess, &code);
    CloseHandle(elevate.hProcess);
    if (code != 0) {
        error = L"The update couldn't copy its files into " + to.wstring() + L".";
        return false;
    }
    return true;
}

bool restart(const std::wstring& file) {
    const fs::path exe = exeFolder() / L"Glance.exe";
    std::wstring command = inQuotes(exe) + L" --wait-for " + std::to_wstring(GetCurrentProcessId());
    if (!file.empty()) command += L" " + inQuotes(file);
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, exeFolder().c_str(), &startup,
                        &process)) {
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

void cleanUpAfterUpdate() {
    std::error_code ec;
    const fs::path folder = exeFolder();
    const fs::path updates = updatesFolder();
    // Running from inside an update's own folder (the administrator copy step): leave everything be.
    if (!updates.empty()) {
        const fs::path inside = fs::relative(folder, updates, ec);
        if (!ec && !inside.empty() && *inside.begin() != L"..") return;
    }
    for (const auto& entry : fs::recursive_directory_iterator(folder, ec)) {
        if (entry.is_regular_file(ec) && entry.path().extension() == L".old") fs::remove(entry.path(), ec);
    }
    if (!updates.empty()) {
        for (const auto& entry : fs::directory_iterator(updates, ec)) {
            if (entry.is_directory(ec)) fs::remove_all(entry.path(), ec);
        }
    }
}

bool handleCommandLine(int argc, wchar_t** argv, int& exitCode) {
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"update" && argc == 2) {
            // Check and say; never install from the command line.
            const UpdateCheck::Result result = check();
            std::wstring text = describe(result);
            if (result.kind == UpdateCheck::Result::Available) text += L" Open Glance's Settings > Updates to install it.";
            writeConsoleOrBox(text, result.kind == UpdateCheck::Result::Error);
            exitCode = result.kind == UpdateCheck::Result::Error ? 1 : 0;
            return true;
        }
        if (arg == L"--apply-update" && i + 2 < argc) {
            std::wstring error;
            exitCode = copyInto(argv[i + 1], argv[i + 2], error) ? 0 : 1;
            return true;
        }
        if (arg == L"--wait-for" && i + 1 < argc) {
            // Started by an update: let the old Glance finish closing (and save its settings) first.
            const DWORD id = static_cast<DWORD>(wcstoul(argv[i + 1], nullptr, 10));
            if (HANDLE old = OpenProcess(SYNCHRONIZE, FALSE, id)) {
                WaitForSingleObject(old, 15000);
                CloseHandle(old);
            }
        }
    }
    return false;
}

}  // namespace Updater
