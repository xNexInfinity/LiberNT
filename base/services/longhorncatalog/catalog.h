/*
 * Longhorn-inspired metadata catalog API.
 * Independent implementation; no leaked Microsoft source is used.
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
typedef struct _LHCATALOG_ENTRY {
    WCHAR Name[LHCATALOG_NAME_MAX];
    ULONGLONG Size;
    FILETIME CreationTime;
    FILETIME LastWriteTime;
    DWORD Attributes;
    BOOL IsDirectory;
} LHCATALOG_ENTRY, *PLHCATALOG_ENTRY;
typedef BOOL (CALLBACK *LHCATALOG_ENUM_CALLBACK)(const LHCATALOG_ENTRY *, PVOID);
LHCATALOG_API BOOL WINAPI LhCatalogGetEntry(LPCWSTR Path, PLHCATALOG_ENTRY Entry);
LHCATALOG_API DWORD WINAPI LhCatalogEnumerateDirectory(LPCWSTR Directory, LHCATALOG_ENUM_CALLBACK Callback, PVOID Context);
/* Append a metadata snapshot to a versioned, append-only catalog file. */
LHCATALOG_API BOOL WINAPI LhCatalogStoreAppend(LPCWSTR StorePath, const LHCATALOG_ENTRY *Entry);
/* Read stored snapshots in insertion order; callback FALSE stops normally. */
LHCATALOG_API DWORD WINAPI LhCatalogEnumerateStore(LPCWSTR StorePath, LHCATALOG_ENUM_CALLBACK Callback, PVOID Context);
#ifdef __cplusplus
}
#endif
