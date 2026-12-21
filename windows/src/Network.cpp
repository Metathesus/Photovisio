#include "Network.h"
#include "Common.h"
#include <shlobj.h>
#include <lm.h>
#include <winnetwk.h>
#include <algorithm>
#include <set>
#include <mutex>
#include <functiondiscovery.h>
#include <functiondiscoverycategories.h>
#include <functiondiscoverynotification.h>
#include <propkey.h>

namespace Network {
using namespace std;

wstring server(const wstring &path) {
    if (!path.starts_with(root) || path.size() < 3 || path[2] == L'\\' || path.starts_with(L"\\\\?\\") ||
        path.starts_with(L"\\\\.\\"))
        return {};
    return path.substr(0, path.find(L'\\', 2));
}
bool container(const wstring &path) {
    return path == root || (!path.empty() && server(path) == path);
}
bool share(const wstring &path) {
    auto host = server(path);
    return !host.empty() && path.size() > host.size() + 1 && path.find(L'\\', host.size() + 1) == wstring::npos;
}
bool visibleShare(const wstring &name, DWORD type) {
    return !name.empty() && name.back() != L'$' && (type & (STYPE_MASK | STYPE_SPECIAL)) == STYPE_DISKTREE;
}
// Paths are normalized by the address editor. No filesystem calls for breadcrumbs.
vector<wstring> ancestors(const wstring &path) {
    vector<wstring> result;
    size_t i = 0;
    if (path.starts_with(root)) {
        result.push_back(root);
        i = 2;
    } else if (path.size() >= 3 && path[1] == L':') {
        result.push_back(path.substr(0, 3));
        i = 3;
    }
    while (i < path.size()) {
        auto end = path.find(L'\\', i);
        if (end != i)
            result.push_back(path.substr(0, end));
        if (end == wstring::npos)
            break;
        i = end + 1;
    }
    return result;
}

// Windows also reports computers asynchronously via Function Discovery. Only
// use the advertised computer name. No connection to a share is made here.
class AdvertisedComputers final : public IFunctionDiscoveryNotification {
    LONG refs = 1;
    mutex guard;
    vector<wstring> names;

  public:
    HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~AdvertisedComputers() {
        if (done)
            CloseHandle(done);
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override {
        auto n = InterlockedDecrement(&refs);
        if (!n)
            delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (iid != IID_IUnknown && iid != __uuidof(IFunctionDiscoveryNotification))
            return E_NOINTERFACE;
        *out = static_cast<IFunctionDiscoveryNotification *>(this);
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnError(HRESULT, FDQUERYCONTEXT, const WCHAR *) override {
        SetEvent(done);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnEvent(DWORD event, FDQUERYCONTEXT, const WCHAR *) override {
        if (event == FD_EVENTID_SEARCHCOMPLETE)
            SetEvent(done);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnUpdate(QueryUpdateAction change, FDQUERYCONTEXT, IFunctionInstance *item) override {
        if (!item || change == QUA_REMOVE)
            return S_OK;
        ComPtr<IPropertyStore> props;
        if (FAILED(item->OpenPropertyStore(STGM_READ, props.put())))
            return S_OK;
        PROPVARIANT value{};
        if (SUCCEEDED(props->GetValue(PKEY_ComputerName, &value)) && value.vt == VT_LPWSTR && value.pwszVal) {
            wstring name = value.pwszVal;
            if (name.starts_with(root))
                name.erase(0, 2);
            if (!name.empty() && name != L"." && name != L".." &&
                name.find_first_of(L"\\/:*?\"<>|") == wstring::npos) {
                lock_guard lock(guard);
                names.push_back(root + name);
            }
        }
        PropVariantClear(&value);
        return S_OK;
    }
    vector<wstring> take() {
        lock_guard lock(guard);
        return move(names);
    }
};
static vector<wstring> advertised(const function<bool()> &cancelled) {
    ComPtr<IFunctionDiscovery> provider;
    if (FAILED(CoCreateInstance(__uuidof(FunctionDiscovery), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(provider.put()))))
        return {};
    ComPtr<AdvertisedComputers> notification;
    *notification.put() = new AdvertisedComputers();
    ComPtr<IFunctionInstanceCollectionQuery> query;
    if (!notification->done ||
        FAILED(provider->CreateInstanceCollectionQuery(FCTN_CATEGORY_WSDISCOVERY, nullptr, FALSE, notification.get(),
                                                       nullptr, query.put())))
        return {};
    ComPtr<IFunctionInstanceCollection> initial;
    HRESULT result = query->Execute(initial.put());
    if (FAILED(result) && result != E_PENDING)
        return {};
    if (initial) {
        DWORD n = 0;
        initial->GetCount(&n);
        for (DWORD i = 0; i < n && !cancelled(); ++i) {
            ComPtr<IFunctionInstance> item;
            if (SUCCEEDED(initial->Item(i, item.put())))
                notification->OnUpdate(QUA_ADD, 0, item.get());
        }
    }
    for (int i = 0; i < 35 && !cancelled() && WaitForSingleObject(notification->done, 100) == WAIT_TIMEOUT; ++i) {
    }
    query.reset();
    return notification->take();
}

// Use the same virtual Network folder as Explorer. Do not probe hosts or
// enumerate their shares until the user actually opens a particular server.
static void computers(DWORD &error, const function<bool()> &cancelled, const Announce &accept) {
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> children;
    if (FAILED(SHGetKnownFolderItem(FOLDERID_NetworkFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(folder.put()))) ||
        FAILED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(children.put())))) {
        error = ERROR_NO_NETWORK;
        return;
    }
    while (!cancelled()) {
        ComPtr<IShellItem> item;
        if (children->Next(1, item.put(), nullptr) != S_OK)
            break;
        PWSTR raw = nullptr;
        if (FAILED(item->GetDisplayName(SIGDN_DESKTOPABSOLUTEPARSING, &raw)))
            continue;
        wstring host = server(raw);
        CoTaskMemFree(raw);
        if (!host.empty())
            accept(host);
    }
}

vector<Entry> list(const wstring &path, DWORD &error, const function<bool()> &cancelled, const Announce &announce) {
    error = 0;
    if (path == root) {
        vector<Entry> devices;
        set<wstring> seen;
        auto accept = [&](const wstring &host) {
            if (!cancelled() && seen.insert(lowercase(host)).second) {
                devices.push_back({{host}, true});
                if (announce)
                    announce(host);
            }
        };
        for (auto &host : advertised(cancelled))
            accept(host);
        if (!cancelled())
            computers(error, cancelled, accept);
        if (!devices.empty())
            error = 0;
        return devices;
    }
    vector<Entry> result;
    DWORD resume = 0;
    while (!cancelled()) {
        LPBYTE buffer = nullptr;
        DWORD entries = 0, total = 0;
        auto code = NetShareEnum(const_cast<LPWSTR>(path.c_str()), 1, &buffer, MAX_PREFERRED_LENGTH, &entries, &total,
                                 &resume);
        if (code == NERR_Success || code == ERROR_MORE_DATA) {
            auto shares = reinterpret_cast<SHARE_INFO_1 *>(buffer);
            for (DWORD i = 0; i < entries; ++i) {
                wstring name = shares[i].shi1_netname;
                if (visibleShare(name, shares[i].shi1_type))
                    result.push_back({{childPath(path, name)}, true});
            }
        } else
            error = code;
        if (buffer)
            NetApiBufferFree(buffer);
        if (code != ERROR_MORE_DATA || !entries)
            break;
    }
    return result;
}

wstring driveLabel(const wstring &drive, bool fr) {
    const auto letter = drive.substr(0, 2);
    wchar_t volume[1024]{};
    const UINT type = GetDriveTypeW(drive.c_str());
    wstring label;
    if (type == DRIVE_REMOTE) {
        DWORD n = DWORD(std::size(volume));
        if (WNetGetConnectionW(letter.c_str(), volume, &n) == NO_ERROR)
            label = volume;
        else
            label = fr ? L"Lecteur réseau" : L"Network drive";
    } else {
        DWORD mode = 0;
        SetThreadErrorMode(SEM_FAILCRITICALERRORS, &mode);
        if (GetVolumeInformationW(drive.c_str(), volume, DWORD(std::size(volume)), nullptr, nullptr, nullptr, nullptr,
                                  0))
            label = volume;
        SetThreadErrorMode(mode, nullptr);
        if (label.empty()) {
            switch (type) {
            case DRIVE_CDROM:
                label = fr ? L"Lecteur CD/DVD" : L"CD/DVD drive";
                break;
            case DRIVE_REMOVABLE:
                label = fr ? L"Disque amovible" : L"Removable drive";
                break;
            default:
                label = fr ? L"Disque local" : L"Local disk";
                break;
            }
        }
    }
    return label + L" (" + letter + L")";
}
} // namespace Network
