#include "desktop.hpp"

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

void RiffDesktop::identify(int64_t window, const String &name) {
    const Char16String wide = name.utf16();
    const auto *id = reinterpret_cast<const wchar_t *>(wide.get_data());

    // Held until the game ends; Windows closes it.
    static HANDLE open = nullptr;
    if (!open) open = CreateMutexW(nullptr, FALSE, id);

    IPropertyStore *store = nullptr;
    if (FAILED(SHGetPropertyStoreForWindow(reinterpret_cast<HWND>(window), IID_PPV_ARGS(&store)))) return;
    PROPVARIANT value;
    if (SUCCEEDED(InitPropVariantFromString(id, &value))) {
        store->SetValue(PKEY_AppUserModel_ID, value);
        store->Commit();
        PropVariantClear(&value);
    }
    store->Release();
}

void RiffDesktop::_bind_methods() {
    ClassDB::bind_static_method("RiffDesktop", D_METHOD("identify", "window", "name"), &RiffDesktop::identify);
}
