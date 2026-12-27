#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <stdint.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static const WCHAR settings_key[] = L"Software\\Orbit";

int32_t orbit_preferred_english(void) {
    WCHAR language[3] = {0};
    DWORD bytes = sizeof(language);
    if (RegGetValueW(HKEY_CURRENT_USER, settings_key, L"Language", RRF_RT_REG_SZ,
                     NULL, language, &bytes) == ERROR_SUCCESS && bytes == sizeof(language)) {
        if (wcscmp(language, L"en") == 0) return 1;
        if (wcscmp(language, L"ja") == 0) return 0;
    }
    return PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_JAPANESE;
}

int32_t orbit_save_english(int32_t english) {
    const WCHAR *language = english ? L"en" : L"ja";
    return RegSetKeyValueW(HKEY_CURRENT_USER, settings_key, L"Language", REG_SZ,
                           language, sizeof(L"en")) == ERROR_SUCCESS;
}

int32_t orbit_prefer_dark(void) {
    const WCHAR key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
    DWORD light = 1;
    DWORD bytes = sizeof(light);
    return RegGetValueW(HKEY_CURRENT_USER, key, L"AppsUseLightTheme", RRF_RT_REG_DWORD,
                        NULL, &light, &bytes) == ERROR_SUCCESS && light == 0;
}

// Return the UTF-8 length, 0 on cancellation, or -1 on error.
int32_t orbit_pick_folder(uint8_t *out, size_t capacity, int32_t english) {
    if (!out || !capacity || capacity > INT_MAX) return -1;
    if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) return -1;

    int32_t result = -1;
    IFileOpenDialog *dialog = NULL;
    IShellItem *item = NULL;
    PWSTR path = NULL;
    FILEOPENDIALOGOPTIONS options;
    HRESULT hr = CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER,
                                  &IID_IFileOpenDialog, (void **)&dialog);
    if (FAILED(hr) || FAILED(IFileOpenDialog_GetOptions(dialog, &options))) goto done;
    options |= FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST |
               FOS_NOCHANGEDIR | FOS_DONTADDTORECENT;
    if (FAILED(IFileOpenDialog_SetOptions(dialog, options))) goto done;
    IFileOpenDialog_SetTitle(dialog, english ? L"Select a folder" : L"フォルダーの選択");
    IFileOpenDialog_SetOkButtonLabel(dialog, english ? L"Select Folder" : L"フォルダーを選択");
    hr = IFileOpenDialog_Show(dialog, GetActiveWindow());
    if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) result = 0;
    if (FAILED(hr) || FAILED(IFileOpenDialog_GetResult(dialog, &item))) goto done;
    if (FAILED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &path))) goto done;
    int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path, -1,
                                    (char *)out, (int)capacity, NULL, NULL);
    if (bytes > 1) result = bytes - 1;
done:
    CoTaskMemFree(path);
    if (item) IShellItem_Release(item);
    if (dialog) IFileOpenDialog_Release(dialog);
    CoUninitialize();
    return result;
}

// Open Explorer with the item selected. Never interpret the path as a command.
int32_t orbit_reveal(const uint8_t *path, size_t len) {
    if (!path || !len || len > 98304 || memchr(path, 0, len)) return 0;
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)path,
                                    (int)len, NULL, 0);
    if (count <= 0 || count >= 32768) return 0;
    PWSTR input = malloc((count + 1) * sizeof(WCHAR));
    if (!input) return 0;
    int written = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)path,
                                      (int)len, input, count);
    input[count] = 0;
    DWORD size = written == count ? GetFullPathNameW(input, 0, NULL, NULL) : 0;
    PWSTR full = size && size <= 32768 ? malloc(size * sizeof(WCHAR)) : NULL;
    DWORD used = full ? GetFullPathNameW(input, size, full, NULL) : 0;
    free(input);
    int32_t ok = 0;
    if (used && used < size && GetFileAttributesW(full) != INVALID_FILE_ATTRIBUTES &&
        SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) {
        PIDLIST_ABSOLUTE item = NULL;
        SFGAOF attrs = 0;
        if (SUCCEEDED(SHParseDisplayName(full, NULL, &item, SFGAO_FILESYSTEM, &attrs)) &&
            (attrs & SFGAO_FILESYSTEM)) {
            ok = SUCCEEDED(SHOpenFolderAndSelectItems(item, 0, NULL, 0));
        }
        CoTaskMemFree(item);
        CoUninitialize();
    }
    free(full);
    return ok;
}
