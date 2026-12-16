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
#define LHCATALOG_PATH_MAX MAX_PATH
#if defined(LHCATALOG_BUILD)
#define LHCATALOG_API __declspec(dllexport)
#else
#define LHCATALOG_API __declspec(dllimport)
#endif
#pragma pack(push, 4)
typedef struct _LHCATALOG_ENTRY {
    WCHAR Name[LHCATALOG_NAME_MAX];
    WCHAR Path[LHCATALOG_PATH_MAX];
    ULONGLONG Size;
    FILETIME CreationTime;
    FILETIME LastWriteTime;
    DWORD Attributes;
    BOOL IsDirectory;
} LHCATALOG_ENTRY, *PLHCATALOG_ENTRY;
#pragma pack(pop)
typedef BOOL (CALLBACK *LHCATALOG_ENUM_CALLBACK)(const LHCATALOG_ENTRY *, PVOID);

#define LHCATALOG_QUERY_INCLUDE_FILES       0x00000001UL
#define LHCATALOG_QUERY_INCLUDE_DIRECTORIES 0x00000002UL
#define LHCATALOG_QUERY_MIN_SIZE            0x00000004UL
#define LHCATALOG_QUERY_MAX_SIZE            0x00000008UL
#define LHCATALOG_QUERY_MIN_WRITE_TIME      0x00000010UL
#define LHCATALOG_QUERY_MAX_WRITE_TIME      0x00000020UL

typedef struct _LHCATALOG_QUERY {
    DWORD Flags;
    LPCWSTR NameContains;
    LPCWSTR Extension;
    LPCWSTR PathPrefix;
    DWORD RequiredAttributes;
    DWORD ExcludedAttributes;
    ULONGLONG MinimumSize;
    ULONGLONG MaximumSize;
    FILETIME MinimumLastWriteTime;
    FILETIME MaximumLastWriteTime;
} LHCATALOG_QUERY, *PLHCATALOG_QUERY;

LHCATALOG_API BOOL WINAPI LhCatalogGetEntry(LPCWSTR Path, PLHCATALOG_ENTRY Entry);
LHCATALOG_API DWORD WINAPI LhCatalogEnumerateDirectory(LPCWSTR Directory, LHCATALOG_ENUM_CALLBACK Callback, PVOID Context);
LHCATALOG_API BOOL WINAPI LhCatalogStoreAppend(LPCWSTR StorePath, const LHCATALOG_ENTRY *Entry);
LHCATALOG_API BOOL WINAPI LhCatalogStoreUpsert(LPCWSTR StorePath, const LHCATALOG_ENTRY *Entry);
/* Remove a record by canonical or relative filesystem path. */
LHCATALOG_API BOOL WINAPI LhCatalogStoreRemove(LPCWSTR StorePath, LPCWSTR EntryPath);
LHCATALOG_API DWORD WINAPI LhCatalogEnumerateStore(LPCWSTR StorePath, LHCATALOG_ENUM_CALLBACK Callback, PVOID Context);
/* Index a directory tree into the catalog. Reparse points are not followed. */
LHCATALOG_API BOOL WINAPI LhCatalogIndexDirectory(LPCWSTR StorePath, LPCWSTR Directory, BOOL Recursive, LPDWORD IndexedCount);
/* Remove catalog records below Directory when their filesystem paths no longer exist. */
LHCATALOG_API BOOL WINAPI LhCatalogPruneDirectory(LPCWSTR StorePath, LPCWSTR Directory, LPDWORD RemovedCount);
/* Blocking watcher; returns when StopEvent is signaled or an I/O error occurs. */
LHCATALOG_API BOOL WINAPI LhCatalogWatchDirectory(LPCWSTR StorePath, LPCWSTR Directory, HANDLE StopEvent, BOOL Recursive);
/* Case-insensitive substring search over stored entry names and paths. */
LHCATALOG_API DWORD WINAPI LhCatalogSearchStore(LPCWSTR StorePath, LPCWSTR SearchText, LHCATALOG_ENUM_CALLBACK Callback, PVOID Context);
/* Structured metadata query; returns the number of matching records. */
LHCATALOG_API DWORD WINAPI LhCatalogQueryStore(LPCWSTR StorePath, const LHCATALOG_QUERY *Query, LHCATALOG_ENUM_CALLBACK Callback, PVOID Context);
#ifdef __cplusplus
}
#endif
