/*
 * PROJECT:     LiberNT Longhorn-inspired components
 * FILE:        catalog_query.c
 * PURPOSE:     Structured metadata queries over the persistent catalog
 */
#define LHCATALOG_BUILD
#include <windows.h>
#include <wchar.h>
#include "catalog.h"

typedef struct _LH_QUERY_CONTEXT {
    const LHCATALOG_QUERY *Query;
    LHCATALOG_ENUM_CALLBACK Callback;
    PVOID Context;
    DWORD Matches;
} LH_QUERY_CONTEXT;

static BOOL
LhQueryContains(LPCWSTR Text, LPCWSTR Needle)
{
    DWORD TextLength, NeedleLength, Index;
    if (!Needle || !Needle[0])
        return TRUE;
    TextLength = (DWORD)lstrlenW(Text);
    NeedleLength = (DWORD)lstrlenW(Needle);
    if (NeedleLength > TextLength)
        return FALSE;
    for (Index = 0; Index <= TextLength - NeedleLength; ++Index)
        if (CompareStringOrdinal(Text + Index, NeedleLength,
                                 Needle, NeedleLength, TRUE) == CSTR_EQUAL)
            return TRUE;
    return FALSE;
}

static BOOL
LhQueryExtensionMatches(const LHCATALOG_ENTRY *Entry, LPCWSTR Extension)
{
    LPCWSTR Dot = NULL;
    LPCWSTR Character;
    DWORD ExtensionLength;
    if (!Extension || !Extension[0])
        return TRUE;
    if (Entry->IsDirectory)
        return FALSE;
    for (Character = Entry->Name; *Character; ++Character)
        if (*Character == L'.')
            Dot = Character;
    if (!Dot)
        return FALSE;
    ExtensionLength = (DWORD)lstrlenW(Extension);
    return CompareStringOrdinal(Dot, -1, Extension, ExtensionLength, TRUE) == CSTR_EQUAL;
}

static BOOL
LhQueryPathPrefix(LPCWSTR Path, LPCWSTR Prefix)
{
    DWORD Length;
    WCHAR Last;
    if (!Prefix || !Prefix[0])
        return TRUE;
    Length = (DWORD)lstrlenW(Prefix);
    if (Length >= LHCATALOG_PATH_MAX ||
        (DWORD)lstrlenW(Path) < Length)
        return FALSE;
    if (CompareStringOrdinal(Path, Length, Prefix, Length, TRUE) != CSTR_EQUAL)
        return FALSE;
    if (Path[Length] == UNICODE_NULL)
        return TRUE;
    Last = Prefix[Length - 1];
    return Last == L'\\' || Last == L'/' ||
           Path[Length] == L'\\' || Path[Length] == L'/';
}

static BOOL
LhQueryMatch(const LHCATALOG_ENTRY *Entry, const LHCATALOG_QUERY *Query)
{
    DWORD KindFlags = Query->Flags &
        (LHCATALOG_QUERY_INCLUDE_FILES | LHCATALOG_QUERY_INCLUDE_DIRECTORIES);

    if (KindFlags == 0)
        KindFlags = LHCATALOG_QUERY_INCLUDE_FILES |
                    LHCATALOG_QUERY_INCLUDE_DIRECTORIES;
    if (Entry->IsDirectory &&
        !(KindFlags & LHCATALOG_QUERY_INCLUDE_DIRECTORIES))
        return FALSE;
    if (!Entry->IsDirectory &&
        !(KindFlags & LHCATALOG_QUERY_INCLUDE_FILES))
        return FALSE;
    if (!LhQueryContains(Entry->Name, Query->NameContains) ||
        !LhQueryExtensionMatches(Entry, Query->Extension) ||
        !LhQueryPathPrefix(Entry->Path, Query->PathPrefix))
        return FALSE;
    if ((Entry->Attributes & Query->RequiredAttributes) !=
        Query->RequiredAttributes)
        return FALSE;
    if ((Entry->Attributes & Query->ExcludedAttributes) != 0)
        return FALSE;
    if ((Query->Flags & LHCATALOG_QUERY_MIN_SIZE) &&
        Entry->Size < Query->MinimumSize)
        return FALSE;
    if ((Query->Flags & LHCATALOG_QUERY_MAX_SIZE) &&
        Entry->Size > Query->MaximumSize)
        return FALSE;
    if ((Query->Flags & LHCATALOG_QUERY_MIN_WRITE_TIME) &&
        CompareFileTime(&Entry->LastWriteTime,
                        &Query->MinimumLastWriteTime) < 0)
        return FALSE;
    if ((Query->Flags & LHCATALOG_QUERY_MAX_WRITE_TIME) &&
        CompareFileTime(&Entry->LastWriteTime,
                        &Query->MaximumLastWriteTime) > 0)
        return FALSE;
    return TRUE;
}

static BOOL CALLBACK
LhQueryRecord(const LHCATALOG_ENTRY *Entry, PVOID Parameter)
{
    LH_QUERY_CONTEXT *Context = (LH_QUERY_CONTEXT *)Parameter;
    if (!LhQueryMatch(Entry, Context->Query))
        return TRUE;
    ++Context->Matches;
    return Context->Callback(Entry, Context->Context);
}

DWORD WINAPI
LhCatalogQueryStore(LPCWSTR StorePath,
                    const LHCATALOG_QUERY *Query,
                    LHCATALOG_ENUM_CALLBACK Callback,
                    PVOID Context)
{
    LH_QUERY_CONTEXT QueryContext;
    DWORD Result;

    if (!StorePath || !StorePath[0] || !Query || !Callback ||
        (Query->Flags & ~(LHCATALOG_QUERY_INCLUDE_FILES |
                          LHCATALOG_QUERY_INCLUDE_DIRECTORIES |
                          LHCATALOG_QUERY_MIN_SIZE |
                          LHCATALOG_QUERY_MAX_SIZE |
                          LHCATALOG_QUERY_MIN_WRITE_TIME |
                          LHCATALOG_QUERY_MAX_WRITE_TIME)) ||
        (Query->RequiredAttributes & Query->ExcludedAttributes) ||
        ((Query->Flags & LHCATALOG_QUERY_MIN_SIZE) &&
         (Query->Flags & LHCATALOG_QUERY_MAX_SIZE) &&
         Query->MinimumSize > Query->MaximumSize) ||
        ((Query->Flags & LHCATALOG_QUERY_MIN_WRITE_TIME) &&
         (Query->Flags & LHCATALOG_QUERY_MAX_WRITE_TIME) &&
         CompareFileTime(&Query->MinimumLastWriteTime,
                         &Query->MaximumLastWriteTime) > 0) ||
        (Query->PathPrefix &&
         lstrlenW(Query->PathPrefix) >= LHCATALOG_PATH_MAX) ||
        (Query->Extension &&
         (Query->Extension[0] != L'.' ||
          Query->Extension[1] == UNICODE_NULL ||
          lstrlenW(Query->Extension) >= LHCATALOG_NAME_MAX ||
          wcspbrk(Query->Extension, L"\\/::*?\"<>|") != NULL)))
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return (DWORD)-1;
    }

    QueryContext.Query = Query;
    QueryContext.Callback = Callback;
    QueryContext.Context = Context;
    QueryContext.Matches = 0;

    Result = LhCatalogEnumerateStore(StorePath, LhQueryRecord, &QueryContext);
    return Result == (DWORD)-1 ? Result : QueryContext.Matches;
}
