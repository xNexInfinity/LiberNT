#include <apitest.h>
#include <windows.h>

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
typedef DWORD (WINAPI *PFN_ENUM_DIRECTORY)(LPCWSTR, BOOL (CALLBACK *)(const LHCATALOG_ENTRY *, PVOID), PVOID);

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
    PFN_ENUM_DIRECTORY EnumerateDirectory;
    WCHAR TempPath[MAX_PATH], StorePath[MAX_PATH], FilePath[MAX_PATH];
    HANDLE File;
    DWORD Written = 0, Count = 0, DirectoryCount = 0, PathLength;
    LHCATALOG_ENTRY Entry;
    BOOL HaveStore = FALSE, HaveFile = FALSE;

    Module = LoadLibraryW(L"longhorncatalog.dll");
    if (!Module) {
        skip("longhorncatalog.dll is not installed\n");
        return;
    }

    StoreAppend = (PFN_STORE_APPEND)GetProcAddress(Module, "LhCatalogStoreAppend");
    EnumerateStore = (PFN_ENUM_STORE)GetProcAddress(Module, "LhCatalogEnumerateStore");
    GetEntry = (PFN_GET_ENTRY)GetProcAddress(Module, "LhCatalogGetEntry");
    EnumerateDirectory = (PFN_ENUM_DIRECTORY)GetProcAddress(Module, "LhCatalogEnumerateDirectory");
    ok(StoreAppend != NULL, "LhCatalogStoreAppend export missing\n");
    ok(EnumerateStore != NULL, "LhCatalogEnumerateStore export missing\n");
    ok(GetEntry != NULL, "LhCatalogGetEntry export missing\n");
    ok(EnumerateDirectory != NULL, "LhCatalogEnumerateDirectory export missing\n");
    if (!StoreAppend || !EnumerateStore || !GetEntry || !EnumerateDirectory)
        goto Cleanup;

    ZeroMemory(StorePath, sizeof(StorePath));
    ZeroMemory(FilePath, sizeof(FilePath));
    PathLength = GetTempPathW(MAX_PATH, TempPath);
    ok(PathLength != 0 && PathLength < MAX_PATH, "GetTempPathW failed\n");
    if (PathLength == 0 || PathLength >= MAX_PATH)
        goto Cleanup;

    if (!GetTempFileNameW(TempPath, L"lhc", 0, StorePath)) {
        ok(FALSE, "Could not create temporary store path\n");
        goto Cleanup;
    }
    if (GetFileAttributesW(StorePath) != INVALID_FILE_ATTRIBUTES) {
        DeleteFileW(StorePath);
        HaveStore = TRUE;
    }
    ok(HaveStore, "Temporary store path was not created\n");
    if (!HaveStore)
        goto Cleanup;

    if (!GetTempFileNameW(TempPath, L"lhf", 0, FilePath)) {
        ok(FALSE, "Could not create temporary data file\n");
        goto Cleanup;
    }
    if (GetFileAttributesW(FilePath) == INVALID_FILE_ATTRIBUTES)
        goto Cleanup;
    HaveFile = TRUE;

    File = CreateFileW(FilePath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    ok(File != INVALID_HANDLE_VALUE, "CreateFile failed: %lu\n", GetLastError());
    if (File == INVALID_HANDLE_VALUE)
        goto Cleanup;

    ok(WriteFile(File, "catalog-test", 12, &Written, NULL) && Written == 12,
       "Could not write test data\n");
    CloseHandle(File);
    if (Written != 12)
        goto Cleanup;

    if (!GetEntry(FilePath, &Entry)) {
        ok(FALSE, "LhCatalogGetEntry failed: %lu\n", GetLastError());
        goto Cleanup;
    }
    ok(Entry.Size == 12, "Expected 12 bytes, got %I64u\n", Entry.Size);
    if (Entry.Size != 12)
        goto Cleanup;

    ok(StoreAppend(StorePath, &Entry), "First append failed: %lu\n", GetLastError());
    ok(StoreAppend(StorePath, &Entry), "Second append failed: %lu\n", GetLastError());
    ok(EnumerateStore(StorePath, CountEntry, &Count) == 2,
       "Expected two stored entries\n");
    ok(Count == 2, "Callback saw %lu entries\n", Count);

    ok(EnumerateDirectory(TempPath, CountEntry, &DirectoryCount) != (DWORD)-1,
       "Directory enumeration failed: %lu\n", GetLastError());
    ok(DirectoryCount >= 1, "Expected at least one entry in temporary directory\n");

Cleanup:
    if (HaveFile)
        DeleteFileW(FilePath);
    if (HaveStore)
        DeleteFileW(StorePath);
    FreeLibrary(Module);
}
