#include "ShellActions.h"
#include "FileCommands.h"
#include "Language.h"
#include <shlwapi.h>

namespace Files {
using namespace std;

// Keep a right-button drag alive until the user releases that button.
// The destination shell folder supplies the choice of operation.
class RightDragSource final : public IDropSource {
    LONG references = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (iid != IID_IUnknown && iid != IID_IDropSource) return E_NOINTERFACE;
        *out = static_cast<IDropSource *>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&references); }
    ULONG STDMETHODCALLTYPE Release() override {
        auto remaining = InterlockedDecrement(&references);
        if (!remaining) delete this;
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escape, DWORD keys) override {
        if (escape || (keys & MK_LBUTTON)) return DRAGDROP_S_CANCEL;
        return (keys & MK_RBUTTON) ? S_OK : DRAGDROP_S_DROP;
    }
    HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; }
};

wstring choose(HWND owner) {
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog,
                                reinterpret_cast<void **>(dialog.put()))))
        return {};
    dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_DONTADDTORECENT);
    ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    if (FAILED(dialog->Show(owner)) || FAILED(dialog->GetResult(item.put())) ||
        FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
        return {};
    wstring result(path);
    CoTaskMemFree(path);
    return result;
}

ComPtr<IDropTarget> target(HWND owner, const wstring &directory) {
    ComPtr<IShellItem> item;
    ComPtr<IDropTarget> drop;
    if (SUCCEEDED(SHCreateItemFromParsingName(directory.c_str(), nullptr, IID_IShellItem,
                                              reinterpret_cast<void **>(item.put()))))
        item->BindToHandler(nullptr, BHID_SFUIObject, IID_IDropTarget, reinterpret_cast<void **>(drop.put()));
    return drop;
}

static bool sendDrop(HWND owner, IDataObject *data, const wstring &directory, Undo *undo, DWORD effect) {
    auto drop = target(owner, directory);
    if (!drop || !data) return false;
    const DWORD key = effect == DROPEFFECT_MOVE ? MK_SHIFT : MK_CONTROL;
    const DWORD requested = effect;
    if (FAILED(drop->DragEnter(data, key | MK_LBUTTON, {}, &effect)) || !(effect & requested)) {
        drop->DragLeave();
        return false;
    }
    effect = requested;
    auto hr = undo ? undo->drop(drop.get(), data, key, {}, &effect, directory)
                   : drop->Drop(data, key, {}, &effect);
    return SUCCEEDED(hr);
}
bool paste(HWND owner, IDataObject *data, const wstring &directory, Undo *undo) {
    if (!data) return false;
    FORMATETC type{CLIPFORMAT(RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT)), nullptr, DVASPECT_CONTENT, -1,
                   TYMED_HGLOBAL};
    STGMEDIUM medium{};
    DWORD effect = DROPEFFECT_COPY;
    if (SUCCEEDED(data->GetData(&type, &medium))) {
        if (auto *p = static_cast<DWORD *>(GlobalLock(medium.hGlobal))) {
            if (*p == DROPEFFECT_MOVE) effect = DROPEFFECT_MOVE;
            GlobalUnlock(medium.hGlobal);
        }
        ReleaseStgMedium(&medium);
    }
    // A clipboard paste is a left-button drop. Omitting the button at DragEnter
    // triggers Explorer's "Copy here / Move here" menu at the supplied point.
    return sendDrop(owner,data,directory,undo,effect);
}

static ComPtr<IShellItemArray> shellItems(const vector<wstring>& paths) {
    vector<PCIDLIST_ABSOLUTE> ids;
    for (auto &path : paths) {
        auto id = ILCreateFromPathW(path.c_str());
        if (!id) break;
        ids.push_back(id);
    }
    ComPtr<IShellItemArray> items;
    if (!ids.empty() && ids.size() == paths.size())
        SHCreateShellItemArrayFromIDLists(UINT(ids.size()), ids.data(), items.put());
    for (auto id : ids) ILFree(const_cast<PIDLIST_ABSOLUTE>(id));
    return items;
}

bool transfer(HWND owner,const vector<wstring>& paths,const wstring& directory,bool move,Undo &undo) {
    auto items=shellItems(paths);
    ComPtr<IDataObject> data;
    return items && SUCCEEDED(items->BindToHandler(nullptr,BHID_DataObject,IID_IDataObject,
                                 reinterpret_cast<void **>(data.put()))) &&
        sendDrop(owner,data.get(),directory,&undo,move ? DROPEFFECT_MOVE : DROPEFFECT_COPY);
}

void perform(HWND owner, Action action, const wstring &directory, const vector<wstring> &paths, const wstring &name,
             Undo *undo) {
    auto warn = [&] {
        MessageBoxW(owner,
                    tr(L"Opération impossible. Vérifiez le chemin et vos droits d’accès.",
                       L"Operation failed. Check the path and access permissions."),
                    L"Photovisio", MB_ICONWARNING);
    };
    if (action == Paste) {
        ComPtr<IDataObject> data;
        if (FAILED(OleGetClipboard(data.put())) || !paste(owner, data.get(), directory, undo))
            warn();
        return;
    }
    if (paths.empty())
        return;
    if (action == Reveal) {
        auto id = ILCreateFromPathW(paths.front().c_str());
        if (id) {
            SHOpenFolderAndSelectItems(id, 0, nullptr, 0);
            ILFree(id);
        }
        return;
    }
    auto items=shellItems(paths);
    if (!items)
        return warn();
    if (action == Recycle || action == Permanent || action == Rename) {
        ComPtr<IFileOperation> op;
        if (FAILED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOperation,
                                    reinterpret_cast<void **>(op.put()))))
            return warn();
        op->SetOwnerWindow(owner);
        if (FAILED(op->SetOperationFlags(action==Permanent ? FOF_WANTNUKEWARNING :
                FOFX_ADDUNDORECORD | FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOF_WANTNUKEWARNING))) return warn();
        if (action != Rename) {
            wstring prompt = to_wstring(paths.size()) + tr(L" élément(s) à supprimer. Sans corbeille, notamment sur "
                                                           L"le réseau, la suppression sera définitive. Continuer ?",
                                                           L" item(s) to delete. Without a recycle bin, including on "
                                                           L"network shares, deletion is permanent. Continue?");
            if (action==Permanent) prompt=tr(L"Supprimer définitivement sans passer par la corbeille ?\nÉléments : ",
                                              L"Permanently delete without using the Recycle Bin?\nItems: ")+to_wstring(paths.size());
            if (paths.size()==1) prompt+=L"\n\n"+paths.front();
            if (MessageBoxW(owner, prompt.c_str(), L"Photovisio", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
                return;
            if (FAILED(op->DeleteItems(items.get())))
                return warn();
        } else {
            ComPtr<IShellItem> item;
            if (name.empty() || name == L"." || name == L".." ||
                name.find_first_of(L"\\/:*?\"<>|") != wstring::npos || FAILED(items->GetItemAt(0, item.put())) ||
                FAILED(op->RenameItem(item.get(), name.c_str(), nullptr)))
                return warn();
        }
        if (FAILED(op->PerformOperations()))
            warn();
        return;
    }
    if (action == Drag) {
        ComPtr<IDataObject> data;
        if (FAILED(items->BindToHandler(nullptr, BHID_DataObject, IID_IDataObject,
                                        reinterpret_cast<void **>(data.put()))))
            return warn();
        DWORD result;
        auto source = GetKeyState(VK_RBUTTON) < 0 ? new RightDragSource : nullptr;
        SHDoDragDrop(owner, data.get(), source, DROPEFFECT_COPY | DROPEFFECT_MOVE, &result);
        if (source) source->Release();
        return;
    }
    ComPtr<IContextMenu> menu;
    if (FAILED(
            items->BindToHandler(nullptr, BHID_SFUIObject, IID_IContextMenu, reinterpret_cast<void **>(menu.put()))))
        return warn();
    HMENU temp = CreatePopupMenu();
    menu->QueryContextMenu(temp, 0, 1, 0x7fff, CMF_NORMAL);
    CMINVOKECOMMANDINFO cmd{sizeof(cmd)};
    cmd.hwnd = owner;
    cmd.lpVerb = action == Cut ? "cut" : "copy";
    cmd.nShow = SW_SHOWNORMAL;
    HRESULT result = menu->InvokeCommand(&cmd);
    DestroyMenu(temp);
    if (FAILED(result))
        warn();
}
} // namespace Files
