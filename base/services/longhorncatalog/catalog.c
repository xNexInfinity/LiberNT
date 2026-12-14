/*
 * PROJECT:     LiberNT Longhorn-inspired components
 * FILE:        catalog.c
 * PURPOSE:     Read-only filesystem metadata catalog API
 */
#define LHCATALOG_BUILD
#include <windows.h>
#include "catalog.h"

BOOL WINAPI
LhCatalogGetEntry(LPCWSTR Path, PLHCATALOG_ENTRY Entry)
{
    WIN32_FILE_ATTRIBUTE_DATA Data;
    DWORD Length;

    if (!Path || !Entry || Path[0] == UNICODE_NULL)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    if (!GetFileAttributesExW(Path, GetFileExInfoStandard, &Data))
        return FALSE;

    ZeroMemory(Entry, sizeof(*Entry));
    Length = GetFullPathNameW(Path, LHCATALOG_PATH_MAX, Entry->Path, NULL);
    if (Length == 0 || Length >= LHCATALOG_PATH_MAX)
    {
        ZeroMemory(Entry, sizeof(*Entry));
        if (Length >= LHCATALOG_PATH_MAX)
            SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return FALSE;
    }

    {
        LPCWSTR Name = Entry->Path;
        LPCWSTR Scan;
        for (Scan = Entry->Path; *Scan; ++Scan)
            if (*Scan == L'\\' || *Scan == L'/')
                Name = Scan + 1;
        if (*Name == UNICODE_NULL)
            Name = Entry->Path;
        lstrcpynW(Entry->Name, Name, LHCATALOG_NAME_MAX);
    }

    Entry->Size = ((ULONGLONG)Data.nFileSizeHigh << 32) | Data.nFileSizeLow;
    Entry->CreationTime = Data.ftCreationTime;
    Entry->LastWriteTime = Data.ftLastWriteTime;
    Entry->Attributes = Data.dwFileAttributes;
    Entry->IsDirectory = (Data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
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
    LPWSTR SearchPath;
    WCHAR FullDirectory[LHCATALOG_PATH_MAX];
    DWORD Required, BufferChars, Length, Count = 0, Error;
    BOOL ContinueEnumeration = TRUE;
    LHCATALOG_ENTRY Entry;

    if (!Directory || !Callback || Directory[0] == UNICODE_NULL)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return (DWORD)-1;
    }

    Required = GetFullPathNameW(Directory, 0, NULL, NULL);
    if (Required == 0)
        return (DWORD)-1;
    if (Required > (MAXDWORD / sizeof(WCHAR)) - 2)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return (DWORD)-1;
    }

    BufferChars = Required + 2;
    SearchPath = (LPWSTR)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                   BufferChars * sizeof(WCHAR));
    if (!SearchPath)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return (DWORD)-1;
    }

    Length = GetFullPathNameW(Directory, LHCATALOG_PATH_MAX,
                              FullDirectory, NULL);
    if (Length == 0 || Length >= LHCATALOG_PATH_MAX - 2)
    {
        Error = Length == 0 ? GetLastError() : ERROR_FILENAME_EXCED_RANGE;
        HeapFree(GetProcessHeap(), 0, SearchPath);
        SetLastError(Error);
        return (DWORD)-1;
    }

    if (FullDirectory[Length - 1] != L'\\' &&
        FullDirectory[Length - 1] != L'/')
        FullDirectory[Length++] = L'\\';
    FullDirectory[Length] = UNICODE_NULL;

    lstrcpynW(SearchPath, FullDirectory, BufferChars);
    Length = (DWORD)lstrlenW(SearchPath);
    SearchPath[Length++] = L'*';
    SearchPath[Length] = UNICODE_NULL;

    FindHandle = FindFirstFileW(SearchPath, &FindData);
    Error = GetLastError();
    HeapFree(GetProcessHeap(), 0, SearchPath);
    if (FindHandle == INVALID_HANDLE_VALUE)
    {
        SetLastError(Error);
        return (DWORD)-1;
    }

    do
    {
        DWORD NameLength;
        if (FindData.cFileName[0] == L'.' &&
            (FindData.cFileName[1] == UNICODE_NULL ||
             (FindData.cFileName[1] == L'.' && FindData.cFileName[2] == UNICODE_NULL)))
            continue;

        ZeroMemory(&Entry, sizeof(Entry));
        lstrcpynW(Entry.Name, FindData.cFileName, LHCATALOG_NAME_MAX);
        NameLength = (DWORD)lstrlenW(FullDirectory);
        if (NameLength + lstrlenW(FindData.cFileName) >= LHCATALOG_PATH_MAX)
        {
            FindClose(FindHandle);
            SetLastError(ERROR_FILENAME_EXCED_RANGE);
            return (DWORD)-1;
        }
        CopyMemory(Entry.Path, FullDirectory, NameLength * sizeof(WCHAR));
        lstrcpynW(Entry.Path + NameLength, FindData.cFileName,
                  LHCATALOG_PATH_MAX - NameLength);
        Entry.Size = ((ULONGLONG)FindData.nFileSizeHigh << 32) |
                     FindData.nFileSizeLow;
        Entry.CreationTime = FindData.ftCreationTime;
        Entry.LastWriteTime = FindData.ftLastWriteTime;
        Entry.Attributes = FindData.dwFileAttributes;
        Entry.IsDirectory = (FindData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

        ++Count;
        if (!Callback(&Entry, Context))
        {
            ContinueEnumeration = FALSE;
            break;
        }
    }
    while (FindNextFileW(FindHandle, &FindData));

    Error = GetLastError();
    FindClose(FindHandle);
    if (ContinueEnumeration && Error != ERROR_NO_MORE_FILES)
    {
        SetLastError(Error);
        return (DWORD)-1;
    }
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
