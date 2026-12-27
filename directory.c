#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { DIRECTORY_PAGE_BYTES = 8192 };

typedef struct {
    HANDLE handle;
    FILE_FULL_DIR_INFO *next;
    _Alignas(8) WCHAR page[];
} Directory;

static HANDLE open_directory(const uint8_t *path, size_t len, WCHAR *buffer) {
    WCHAR *name = buffer + 8;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)path,
                                (int)len, name, (int)len);
    if (!n || n >= 32768) return INVALID_HANDLE_VALUE;
    for (int i = 0; i < n; ++i) {
        if (name[i] == L'/') name[i] = L'\\';
    }
    while (n > 1 && name[n - 1] == L'\\' && name[n - 2] != L':') --n;
    name[n] = 0;

    // Use extended paths for absolute drive and UNC names, even below MAX_PATH.
    if (n >= 3 && name[1] == L':' && name[2] == L'\\') {
        name -= 4;
        memcpy(name, L"\\\\?\\", 4 * sizeof(WCHAR));
    } else if (n >= 3 && name[0] == L'\\' && name[1] == L'\\' &&
               name[2] != L'?' && name[2] != L'.') {
        name -= 6;
        memcpy(name, L"\\\\?\\UNC\\", 8 * sizeof(WCHAR));
    }
    return CreateFileW(name, FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES,
                       FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                       NULL, OPEN_EXISTING,
                       FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
}

uint64_t orbit_directory_open(const uint8_t *path, size_t len) {
    if (!path || !len || len > 98304 || memchr(path, 0, len)) return 0;
    // The path is needed only until CreateFileW returns, so its storage can hold the first page.
    size_t bytes = (len + 9) * sizeof(WCHAR);
    if (bytes < DIRECTORY_PAGE_BYTES) bytes = DIRECTORY_PAGE_BYTES;
    Directory *dir = malloc(sizeof(*dir) + bytes);
    if (!dir) return 0;
    HANDLE handle = open_directory(path, len, dir->page);
    if (handle == INVALID_HANDLE_VALUE) {
        free(dir);
        return 0;
    }
    FILE_ATTRIBUTE_TAG_INFO info;
    if (!GetFileInformationByHandleEx(handle, FileAttributeTagInfo, &info, sizeof(info)) ||
        !(info.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        CloseHandle(handle);
        free(dir);
        return 0;
    }
    dir->handle = handle;
    dir->next = NULL;
    return (uint64_t)(uintptr_t)dir;
}

// Return the UTF-8 length, 0 at end, -1 for a skipped entry or -2 on read failure.
int32_t orbit_directory_next(uint64_t cursor, uint8_t *dest, size_t cap, uint64_t *size, size_t count) {
    Directory *dir = (Directory *)(uintptr_t)cursor;
    if (!dir || !dest || !cap || cap > INT_MAX || !size || !count) return -2;
    for (;;) {
        if (!dir->next) {
            if (!GetFileInformationByHandleEx(dir->handle, FileFullDirectoryInfo,
                                              dir->page, DIRECTORY_PAGE_BYTES)) {
                return GetLastError() == ERROR_NO_MORE_FILES ? 0 : -2;
            }
            dir->next = (FILE_FULL_DIR_INFO *)dir->page;
        }
        FILE_FULL_DIR_INFO *item = dir->next;
        dir->next = item->NextEntryOffset
            ? (FILE_FULL_DIR_INFO *)((uint8_t *)item + item->NextEntryOffset) : NULL;
        if (item->FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) return -1;
        int n = (int)(item->FileNameLength / sizeof(WCHAR));
        if ((n == 1 || n == 2) && item->FileName[0] == L'.' &&
            (n == 1 || item->FileName[1] == L'.')) continue;
        if (n <= 0 || (size_t)n > cap) return -1;
        int bytes = n;
        for (int i = 0; i < n; ++i) {
            if (item->FileName[i] > 127) {
                bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, item->FileName, n,
                                            (char *)dest, (int)cap, NULL, NULL);
                if (!bytes) return -1;
                break;
            }
            dest[i] = (uint8_t)item->FileName[i];
        }
        *size = item->FileAttributes & FILE_ATTRIBUTE_DIRECTORY
            ? UINT64_MAX : (uint64_t)item->EndOfFile.QuadPart;
        return bytes;
    }
}

void orbit_directory_close(uint64_t cursor) {
    Directory *dir = (Directory *)(uintptr_t)cursor;
    if (!dir) return;
    CloseHandle(dir->handle);
    free(dir);
}
