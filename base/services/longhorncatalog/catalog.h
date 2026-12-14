/*
 * Longhorn-inspired metadata catalog API.
 *
 * This is an independent implementation. It does not use leaked Microsoft
 * source code and does not replace the filesystem or its on-disk format.
 */
#pragma once

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LHCATALOG_NAME_MAX 260

typedef struct _LHCATALOG_ENTRY
{
    WCHAR Name[LHCATALOG_NAME_MAX];
    ULONGLONG Size;
    FILETIME CreationTime;
    FILETIME LastWriteTime;
    DWORD Attributes;
    BOOL IsDirectory;
} LHCATALOG_ENTRY, *PLHCATALOG_ENTRY;

typedef BOOL (CALLBACK *LHCATALOG_ENUM_CALLBACK)(
    const LHCATALOG_ENTRY *Entry,
    PVOID Context);

/*
 * Enumerate one directory (non-recursively). Return the number of entries
 * delivered, or (DWORD)-1 on an enumeration error.
 */
DWORD WINAPI LhCatalogEnumerateDirectory(
    LPCWSTR Directory,
    LHCATALOG_ENUM_CALLBACK Callback,
    PVOID Context);

#ifdef __cplusplus
}
#endif
