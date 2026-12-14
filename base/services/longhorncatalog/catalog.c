/*
 * PROJECT:     LiberNT Longhorn-inspired components
 * FILE:        catalog.c
 * PURPOSE:     Read-only filesystem metadata catalog API
 *
 * Metadata is obtained through native Win32 file APIs. The catalog does not
 * alter the filesystem format and does not yet maintain a persistent index.
 */

#define LHCATALOG_BUILD
#include <windows.h>
#include "catalog.h"

BOOL WINAPI
LhCatalogGetEntry(
    LPCWSTR Path,
    PLHCATALOG_ENTRY Entry)
{
    WIN32_FILE_ATTRIBUTE_DATA Data;
    LPCWSTR Name;
    LPCWSTR Scan;

    if (!Path || !Entry || Path[0] == UNICODE_NULL)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    if (!GetFileAttributesExW(Path, GetFileExInfoStandard, &Data))
        return FALSE;

    Name = Path;
    for (Scan = Path; *Scan != UNICODE_NULL; ++Scan)
    {
        if (*Scan == L'\\' || *Scan == L'/')
            Name = Scan + 1;
    }

    if (*Name == UNICODE_NULL)
        Name = Path;

    ZeroMemory(Entry, sizeof(*Entry));
    lstrcpynW(Entry->Name, Name, LHCATALOG_NAME_MAX);
    Entry->Size = ((ULONGLONG)Data.nFileSizeHigh << 32) |
                  Data.nFileSizeLow;
    Entry->CreationTime = Data.ftCreationTime;
    Entry->LastWriteTime = Data.ftLastWriteTime;
    Entry->Attributes = Data.dwFileAttributes;
    Entry->IsDirectory =
        (Data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

    return TRUE;
}

DWORD WINAPI
LhCatalogEnumerateDirectory(
    LPCWSTR Directory,
    LHCATALOG_ENUM_CALLBACK Callback,
    PVOID Context)
{
    WIN32_FIND_DATAW FindData;
    HANDLE FindHandle;
    WCHAR SearchPath[MAX_PATH];
    DWORD Length;
    DWORD Count = 0;
    LHCATALOG_ENTRY Entry;

    if (!Directory || !Callback)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return (DWORD)-1;
    }

    Length = lstrlenW(Directory);
    if (Length == 0 || Length >= MAX_PATH - 3)
    {
        SetLastError(ERROR_INVALID_NAME);
        return (DWORD)-1;
    }

    CopyMemory(SearchPath, Directory, (Length + 1) * sizeof(WCHAR));

    if (SearchPath[Length - 1] != L'\\' &&
        SearchPath[Length - 1] != L'/')
    {
        SearchPath[Length++] = L'\\';
    }

    SearchPath[Length++] = L'*';
    SearchPath[Length] = UNICODE_NULL;

    FindHandle = FindFirstFileW(SearchPath, &FindData);
    if (FindHandle == INVALID_HANDLE_VALUE)
        return (DWORD)-1;

    do
    {
        if ((FindData.cFileName[0] == L'.') &&
            ((FindData.cFileName[1] == UNICODE_NULL) ||
             ((FindData.cFileName[1] == L'.') &&
              (FindData.cFileName[2] == UNICODE_NULL))))
        {
            continue;
        }

        ZeroMemory(&Entry, sizeof(Entry));
        lstrcpynW(Entry.Name, FindData.cFileName, LHCATALOG_NAME_MAX);

        Entry.Size = ((ULONGLONG)FindData.nFileSizeHigh << 32) |
                     FindData.nFileSizeLow;
        Entry.CreationTime = FindData.ftCreationTime;
        Entry.LastWriteTime = FindData.ftLastWriteTime;
        Entry.Attributes = FindData.dwFileAttributes;
        Entry.IsDirectory =
            (FindData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

        ++Count;
        if (!Callback(&Entry, Context))
            break;
    }
    while (FindNextFileW(FindHandle, &FindData));

    FindClose(FindHandle);
    return Count;
}

BOOL WINAPI
DllMain(HINSTANCE Instance, DWORD Reason, LPVOID Reserved)
{
    UNREFERENCED_PARAMETER(Reserved);

    if (Reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(Instance);

    return TRUE;
}
