/*
 * Longhorn-inspired metadata catalog API.
 *
 * Independent implementation; it does not use leaked Microsoft source code
 * and does not replace the filesystem or its on-disk format.
 */
#pragma once

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LHCATALOG_NAME_MAX 260

#if defined(LHCATALOG_BUILD)
#define LHCATALOG_API __declspec(dllexport)
#else
#define LHCATALOG_API __declspec(dllimport)
#endif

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
 * Query metadata for one file or directory.
 * Returns TRUE on success; FALSE on failure (GetLastError has the cause).
 */
LHCATALOG_API BOOL WINAPI
LhCatalogGetEntry(
    LPCWSTR Path,
    PLHCATALOG_ENTRY Entry);

/*
 * Enumerate one directory (non-recursively).
 * Returns the number of entries delivered, or (DWORD)-1 on error.
 * If the callback returns FALSE, enumeration stops and the delivered count
 * is returned normally.
 */
LHCATALOG_API DWORD WINAPI
LhCatalogEnumerateDirectory(
    LPCWSTR Directory,
    LHCATALOG_ENUM_CALLBACK Callback,
    PVOID Context);

#ifdef __cplusplus
}
#endif
