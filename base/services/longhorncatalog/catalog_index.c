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
    if (!LhCatalogStoreAppend(Context->StorePath, Entry)) {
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
