#define LHCATALOG_BUILD
#include <windows.h>
#include "catalog.h"

#define LH_INDEX_MAX_DEPTH 64

typedef struct _LH_INDEX_CONTEXT {
    LPCWSTR StorePath;
    BOOL Recursive;
    DWORD Depth;
    DWORD Indexed;
    DWORD Error;
} LH_INDEX_CONTEXT;

static BOOL CALLBACK
LhIndexEntry(const LHCATALOG_ENTRY *Entry, PVOID Parameter)
{
    LH_INDEX_CONTEXT *Context = (LH_INDEX_CONTEXT *)Parameter;
    if (!LhCatalogStoreUpsert(Context->StorePath, Entry)) {
        Context->Error = GetLastError();
        return FALSE;
    }
    ++Context->Indexed;

    if (Context->Recursive && Entry->IsDirectory &&
        !(Entry->Attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        LH_INDEX_CONTEXT Child;
        DWORD Result;
        if (Context->Depth >= LH_INDEX_MAX_DEPTH) {
            Context->Error = ERROR_DIRECTORY;
            return FALSE;
        }
        Child.StorePath = Context->StorePath;
        Child.Recursive = TRUE;
        Child.Depth = Context->Depth + 1;
        Child.Indexed = 0;
        Child.Error = ERROR_SUCCESS;
        Result = LhCatalogEnumerateDirectory(Entry->Path, LhIndexEntry, &Child);
        Context->Indexed += Child.Indexed;
        if (Result == (DWORD)-1 || Child.Error != ERROR_SUCCESS) {
            Context->Error = Child.Error != ERROR_SUCCESS ? Child.Error : GetLastError();
            return FALSE;
        }
    }
    return TRUE;
}

BOOL WINAPI
LhCatalogIndexDirectory(LPCWSTR StorePath, LPCWSTR Directory,
                        BOOL Recursive, LPDWORD IndexedCount)
{
    LH_INDEX_CONTEXT Context;
    DWORD Result;
    if (IndexedCount) *IndexedCount = 0;
    if (!StorePath || !StorePath[0] || !Directory || !Directory[0]) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    Context.StorePath = StorePath;
    Context.Recursive = Recursive;
    Context.Depth = 0;
    Context.Indexed = 0;
    Context.Error = ERROR_SUCCESS;
    Result = LhCatalogEnumerateDirectory(Directory, LhIndexEntry, &Context);
    if (IndexedCount) *IndexedCount = Context.Indexed;
    if (Result == (DWORD)-1 || Context.Error != ERROR_SUCCESS) {
        SetLastError(Context.Error != ERROR_SUCCESS ? Context.Error : GetLastError());
        return FALSE;
    }
    return TRUE;
}

typedef struct _LH_PRUNE_CONTEXT {
    WCHAR (*Paths)[LHCATALOG_PATH_MAX];
    DWORD Count;
    DWORD Capacity;
    WCHAR Root[LHCATALOG_PATH_MAX];
    DWORD RootLength;
    DWORD Error;
} LH_PRUNE_CONTEXT;

static BOOL CALLBACK
LhCollectPrunePath(const LHCATALOG_ENTRY *Entry, PVOID Parameter)
{
    LH_PRUNE_CONTEXT *Context = (LH_PRUNE_CONTEXT *)Parameter;
    if (CompareStringOrdinal(Entry->Path, Context->RootLength,
                             Context->Root, Context->RootLength, TRUE) != CSTR_EQUAL)
        return TRUE;
    if (Entry->Path[Context->RootLength] == UNICODE_NULL)
        return TRUE;
    if (Context->Count == Context->Capacity) {
        DWORD NewCapacity = Context->Capacity ? Context->Capacity * 2 : 32;
        SIZE_T Bytes = (SIZE_T)NewCapacity * sizeof(*Context->Paths);
        WCHAR (*NewPaths)[LHCATALOG_PATH_MAX];
        if (NewCapacity < Context->Capacity || Bytes / sizeof(*Context->Paths) != NewCapacity) {
            Context->Error = ERROR_NOT_ENOUGH_MEMORY;
            return FALSE;
        }
        if (Context->Paths)
            NewPaths = (WCHAR (*)[LHCATALOG_PATH_MAX])HeapReAlloc(
                GetProcessHeap(), HEAP_ZERO_MEMORY, Context->Paths, Bytes);
        else
            NewPaths = (WCHAR (*)[LHCATALOG_PATH_MAX])HeapAlloc(
                GetProcessHeap(), HEAP_ZERO_MEMORY, Bytes);
        if (!NewPaths) {
            Context->Error = ERROR_NOT_ENOUGH_MEMORY;
            return FALSE;
        }
        Context->Paths = NewPaths;
        Context->Capacity = NewCapacity;
    }
    lstrcpynW(Context->Paths[Context->Count], Entry->Path, LHCATALOG_PATH_MAX);
    ++Context->Count;
    return TRUE;
}

BOOL WINAPI
LhCatalogPruneDirectory(LPCWSTR StorePath, LPCWSTR Directory, LPDWORD RemovedCount)
{
    LH_PRUNE_CONTEXT Context;
    WCHAR Root[LHCATALOG_PATH_MAX];
    DWORD Length, Result, Index, Removed = 0;
    if (RemovedCount) *RemovedCount = 0;
    if (!StorePath || !StorePath[0] || !Directory || !Directory[0]) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    ZeroMemory(&Context, sizeof(Context));
    Length = GetFullPathNameW(Directory, LHCATALOG_PATH_MAX, Root, NULL);
    if (!Length || Length >= LHCATALOG_PATH_MAX - 1) {
        if (Length >= LHCATALOG_PATH_MAX - 1) SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return FALSE;
    }
    if (Root[Length - 1] != L'\\' && Root[Length - 1] != L'/') {
        Root[Length++] = L'\\';
        Root[Length] = UNICODE_NULL;
    }
    lstrcpynW(Context.Root, Root, LHCATALOG_PATH_MAX);
    Context.RootLength = Length;
    Result = LhCatalogEnumerateStore(StorePath, LhCollectPrunePath, &Context);
    if (Result == (DWORD)-1) {
        DWORD Error = GetLastError();
        if (Error == ERROR_FILE_NOT_FOUND || Error == ERROR_PATH_NOT_FOUND)
            return TRUE;
        if (Context.Paths) HeapFree(GetProcessHeap(), 0, Context.Paths);
        SetLastError(Error);
        return FALSE;
    }
    if (Context.Error != ERROR_SUCCESS) {
        DWORD Error = Context.Error;
        if (Context.Paths) HeapFree(GetProcessHeap(), 0, Context.Paths);
        SetLastError(Error);
        return FALSE;
    }
    for (Index = 0; Index < Context.Count; ++Index) {
        if (GetFileAttributesW(Context.Paths[Index]) == INVALID_FILE_ATTRIBUTES) {
            DWORD Error = GetLastError();
            if (Error != ERROR_FILE_NOT_FOUND && Error != ERROR_PATH_NOT_FOUND) {
                if (Context.Paths) HeapFree(GetProcessHeap(), 0, Context.Paths);
                SetLastError(Error);
                return FALSE;
            }
            if (!LhCatalogStoreRemove(StorePath, Context.Paths[Index])) {
                Error = GetLastError();
                if (Context.Paths) HeapFree(GetProcessHeap(), 0, Context.Paths);
                SetLastError(Error);
                return FALSE;
            }
            ++Removed;
        }
    }
    if (Context.Paths) HeapFree(GetProcessHeap(), 0, Context.Paths);
    if (RemovedCount) *RemovedCount = Removed;
    return TRUE;
}
