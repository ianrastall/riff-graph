#include "desktop.hpp"

#include <map>
#include <string>

#include <godot_cpp/core/class_db.hpp>

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <shellapi.h>
#include <shobjidl.h>
#include <propvarutil.h>
// After those: defines the property keys here instead of only declaring them.
#include <initguid.h>
#include <propkey.h>

using namespace godot;

static std::wstring wide(const String &s) { return reinterpret_cast<const wchar_t *>(s.utf16().get_data()); }

static std::map<std::wstring, HANDLE> claims; // used by the main thread only

bool RiffDesktop::claim(const String &name) {
    const std::wstring id = wide(name);
    HANDLE mutex = CreateMutexW(nullptr, FALSE, id.c_str());
    if (!mutex) return false;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return false;
    }
    claims[id] = mutex;
    return true;
}

void RiffDesktop::release(const String &name) {
    const auto found = claims.find(wide(name));
    if (found == claims.end()) return;
    CloseHandle(found->second);
    claims.erase(found);
}

void RiffDesktop::identify(int64_t window, const String &name) {
    const std::wstring id = wide(name);

    // Held until the game ends; Windows closes it.
    static HANDLE open = nullptr;
    if (!open) open = CreateMutexW(nullptr, FALSE, id.c_str());

    IPropertyStore *store = nullptr;
    if (FAILED(SHGetPropertyStoreForWindow(reinterpret_cast<HWND>(window), IID_PPV_ARGS(&store)))) return;
    PROPVARIANT value;
    if (SUCCEEDED(InitPropVariantFromString(id.c_str(), &value))) {
        store->SetValue(PKEY_AppUserModel_ID, value);
        store->Commit();
        PropVariantClear(&value);
    }
    store->Release();
}

void RiffDesktop::_bind_methods() {
    ClassDB::bind_static_method("RiffDesktop", D_METHOD("identify", "window", "name"), &RiffDesktop::identify);
    ClassDB::bind_static_method("RiffDesktop", D_METHOD("claim", "name"), &RiffDesktop::claim);
    ClassDB::bind_static_method("RiffDesktop", D_METHOD("release", "name"), &RiffDesktop::release);
}
