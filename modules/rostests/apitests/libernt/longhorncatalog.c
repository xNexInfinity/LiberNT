#include <apitest.h>
#include <windows.h>
#include <wchar.h>

#define LHCATALOG_NAME_MAX 260
typedef struct _LHCATALOG_ENTRY {
    WCHAR Name[LHCATALOG_NAME_MAX];
    ULONGLONG Size;
    FILETIME CreationTime;
    FILETIME LastWriteTime;
    DWORD Attributes;
    BOOL IsDirectory;
} LHCATALOG_ENTRY;

typedef BOOL (WINAPI *PFN_STORE_APPEND)(LPCWSTR, const LHCATALOG_ENTRY *);
typedef DWORD (WINAPI *PFN_ENUM_STORE)(LPCWSTR, BOOL (CALLBACK *)(const LHCATALOG_ENTRY *, PVOID), PVOID);
typedef BOOL (WINAPI *PFN_GET_ENTRY)(LPCWSTR, LHCATALOG_ENTRY *);

static BOOL CALLBACK
CountEntry(const LHCATALOG_ENTRY *Entry, PVOID Context)
{
    DWORD *Count = (DWORD *)Context;
    if (Entry->Name[0] != UNICODE_NULL)
        ++*Count;
    return TRUE;
}

void
func_longhorncatalog(void)
{
    HMODULE Module;
    PFN_STORE_APPEND StoreAppend;
    PFN_ENUM_STORE EnumerateStore;
    PFN_GET_ENTRY GetEntry;
    WCHAR TempPath[MAX_PATH], StorePath[MAX_PATH], FilePath[MAX_PATH];
    WCHAR TempFile[MAX_PATH];
    HANDLE File;
    DWORD Written, Count = 0;
    LHCATALOG_ENTRY Entry;

    Module = LoadLibraryW(L"longhorncatalog.dll");
    if (!Module) {
        skip("longhorncatalog.dll is not installed\n");
        return;
    }

    StoreAppend = (PFN_STORE_APPEND)GetProcAddress(Module, "LhCatalogStoreAppend");
    EnumerateStore = (PFN_ENUM_STORE)GetProcAddress(Module, "LhCatalogEnumerateStore");
    GetEntry = (PFN_GET_ENTRY)GetProcAddress(Module, "LhCatalogGetEntry");
    ok(StoreAppend != NULL, "LhCatalogStoreAppend export missing\n");
    ok(EnumerateStore != NULL, "LhCatalogEnumerateStore export missing\n");
    ok(GetEntry != NULL, "LhCatalogGetEntry export missing\n");
    if (!StoreAppend || !EnumerateStore || !GetEntry) {
        FreeLibrary(Module);
        return;
    }

    GetTempPathW(MAX_PATH, TempPath);
    GetTempFileNameW(TempPath, L"lhc", 0, StorePath);
    DeleteFileW(StorePath);
    GetTempFileNameW(TempPath, L"lhf", 0, FilePath);

    File = CreateFileW(FilePath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    ok(File != INVALID_HANDLE_VALUE, "CreateFile failed: %lu\n", GetLastError());
    if (File != INVALID_HANDLE_VALUE) {
        WriteFile(File, "catalog-test", 12, &Written, NULL);
        CloseHandle(File);
    }

    ok(GetEntry(FilePath, &Entry), "LhCatalogGetEntry failed: %lu\n", GetLastError());
    ok(Entry.Size == 12, "Expected 12 bytes, got %I64u\n", Entry.Size);
    ok(StoreAppend(StorePath, &Entry), "First append failed: %lu\n", GetLastError());
    ok(StoreAppend(StorePath, &Entry), "Second append failed: %lu\n", GetLastError());
    ok(EnumerateStore(StorePath, CountEntry, &Count) == 2,
       "Expected two stored entries\n");
    ok(Count == 2, "Callback saw %lu entries\n", Count);

    DeleteFileW(FilePath);
    DeleteFileW(StorePath);
    FreeLibrary(Module);
}
