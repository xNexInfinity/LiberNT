#include <apitest.h>
#include <windows.h>

#define LHCATALOG_NAME_MAX 260
#define LHCATALOG_PATH_MAX MAX_PATH
#define LHCATALOG_QUERY_INCLUDE_FILES       0x00000001UL
#define LHCATALOG_QUERY_INCLUDE_DIRECTORIES 0x00000002UL
#define LHCATALOG_QUERY_MIN_SIZE            0x00000004UL
#define LHCATALOG_QUERY_MAX_SIZE            0x00000008UL
#define LHCATALOG_QUERY_MIN_WRITE_TIME      0x00000010UL
#define LHCATALOG_QUERY_MAX_WRITE_TIME      0x00000020UL
#pragma pack(push, 4)
typedef struct _LHCATALOG_ENTRY {
    WCHAR Name[LHCATALOG_NAME_MAX];
    WCHAR Path[LHCATALOG_PATH_MAX];
    ULONGLONG Size;
    FILETIME CreationTime;
    FILETIME LastWriteTime;
    DWORD Attributes;
    BOOL IsDirectory;
} LHCATALOG_ENTRY;
#pragma pack(pop)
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
} LHCATALOG_QUERY;

typedef BOOL (WINAPI *PFN_STORE_APPEND)(LPCWSTR, const LHCATALOG_ENTRY *);
typedef DWORD (WINAPI *PFN_ENUM_STORE)(LPCWSTR, BOOL (CALLBACK *)(const LHCATALOG_ENTRY *, PVOID), PVOID);
typedef BOOL (WINAPI *PFN_GET_ENTRY)(LPCWSTR, LHCATALOG_ENTRY *);
typedef DWORD (WINAPI *PFN_ENUM_DIRECTORY)(LPCWSTR, BOOL (CALLBACK *)(const LHCATALOG_ENTRY *, PVOID), PVOID);
typedef BOOL (WINAPI *PFN_INDEX_DIRECTORY)(LPCWSTR, LPCWSTR, BOOL, LPDWORD);
typedef BOOL (WINAPI *PFN_STORE_REMOVE)(LPCWSTR, LPCWSTR);
typedef BOOL (WINAPI *PFN_PRUNE_DIRECTORY)(LPCWSTR, LPCWSTR, LPDWORD);
typedef DWORD (WINAPI *PFN_SEARCH_STORE)(LPCWSTR, LPCWSTR, BOOL (CALLBACK *)(const LHCATALOG_ENTRY *, PVOID), PVOID);
typedef DWORD (WINAPI *PFN_QUERY_STORE)(LPCWSTR, const LHCATALOG_QUERY *, BOOL (CALLBACK *)(const LHCATALOG_ENTRY *, PVOID), PVOID);
typedef BOOL (WINAPI *PFN_WATCH_DIRECTORY)(LPCWSTR, LPCWSTR, HANDLE, BOOL);

typedef struct _WATCH_TEST_CONTEXT {
    PFN_WATCH_DIRECTORY Watch;
    WCHAR StorePath[MAX_PATH];
    WCHAR Directory[MAX_PATH];
    HANDLE StopEvent;
    BOOL Result;
} WATCH_TEST_CONTEXT;

static DWORD WINAPI
RunCatalogWatcher(PVOID Parameter)
{
    WATCH_TEST_CONTEXT *Context = (WATCH_TEST_CONTEXT *)Parameter;
    Context->Result = Context->Watch(Context->StorePath, Context->Directory,
                                     Context->StopEvent, TRUE);
    return 0;
}

static BOOL CALLBACK
CountEntry(const LHCATALOG_ENTRY *Entry, PVOID Context)
{
    DWORD *Count = (DWORD *)Context;
    if (Entry->Name[0] != UNICODE_NULL && Entry->Path[0] != UNICODE_NULL)
        ++*Count;
    return TRUE;
}

typedef struct _WATCH_SIZE_CONTEXT {
    DWORD Count;
    ULONGLONG Size;
} WATCH_SIZE_CONTEXT;

static BOOL CALLBACK
CaptureEntrySize(const LHCATALOG_ENTRY *Entry, PVOID Parameter)
{
    WATCH_SIZE_CONTEXT *Context = (WATCH_SIZE_CONTEXT *)Parameter;
    ++Context->Count;
    Context->Size = Entry->Size;
    return TRUE;
}

static BOOL CALLBACK
StopAfterOne(const LHCATALOG_ENTRY *Entry, PVOID Context)
{
    DWORD *Count = (DWORD *)Context;
    if (Entry->Name[0] != UNICODE_NULL)
        ++*Count;
    return FALSE;
}

void
func_longhorncatalog(void)
{
    HMODULE Module;
    PFN_STORE_APPEND StoreAppend;
    PFN_ENUM_STORE EnumerateStore;
    PFN_GET_ENTRY GetEntry;
    PFN_ENUM_DIRECTORY EnumerateDirectory;
    PFN_INDEX_DIRECTORY IndexDirectory;
    PFN_STORE_REMOVE StoreRemove;
    PFN_PRUNE_DIRECTORY PruneDirectory;
    PFN_SEARCH_STORE SearchStore;
    PFN_QUERY_STORE QueryStore;
    PFN_WATCH_DIRECTORY WatchDirectory;
    WATCH_TEST_CONTEXT WatchContext;
    HANDLE WatchThread = NULL, StopEvent = NULL;
    WCHAR WatchFile[MAX_PATH], RenamedWatchFile[MAX_PATH];
    WATCH_SIZE_CONTEXT WatchSize;
    WCHAR TempPath[MAX_PATH], StorePath[MAX_PATH], WorkDir[MAX_PATH], FilePath[MAX_PATH];
    WCHAR SubDir[MAX_PATH], NestedFile[MAX_PATH], BadStorePath[MAX_PATH];
    HANDLE File;
    DWORD Written = 0, Count = 0, SearchCount = 0, DirectoryCount = 0;
    DWORD Indexed = 0, StopCount = 0, PathLength, QueryCount = 0;
    LHCATALOG_QUERY Query;
    LHCATALOG_ENTRY Entry, NestedEntry;
    BOOL HaveStore = FALSE, HaveFile = FALSE, HaveWorkDir = FALSE;
    BOOL HaveSubDir = FALSE, HaveNestedFile = FALSE, HaveBadStore = FALSE;
    BOOL HaveWatchFile = FALSE, HaveRenamedWatchFile = FALSE;

    Module = LoadLibraryW(L"longhorncatalog.dll");
    if (!Module) {
        skip("longhorncatalog.dll is not installed\n");
        return;
    }

    StoreAppend = (PFN_STORE_APPEND)GetProcAddress(Module, "LhCatalogStoreAppend");
    EnumerateStore = (PFN_ENUM_STORE)GetProcAddress(Module, "LhCatalogEnumerateStore");
    GetEntry = (PFN_GET_ENTRY)GetProcAddress(Module, "LhCatalogGetEntry");
    EnumerateDirectory = (PFN_ENUM_DIRECTORY)GetProcAddress(Module, "LhCatalogEnumerateDirectory");
    IndexDirectory = (PFN_INDEX_DIRECTORY)GetProcAddress(Module, "LhCatalogIndexDirectory");
    StoreRemove = (PFN_STORE_REMOVE)GetProcAddress(Module, "LhCatalogStoreRemove");
    PruneDirectory = (PFN_PRUNE_DIRECTORY)GetProcAddress(Module, "LhCatalogPruneDirectory");
    WatchDirectory = (PFN_WATCH_DIRECTORY)GetProcAddress(Module, "LhCatalogWatchDirectory");
    SearchStore = (PFN_SEARCH_STORE)GetProcAddress(Module, "LhCatalogSearchStore");
    QueryStore = (PFN_QUERY_STORE)GetProcAddress(Module, "LhCatalogQueryStore");
    ok(StoreAppend != NULL, "LhCatalogStoreAppend export missing\n");
    ok(EnumerateStore != NULL, "LhCatalogEnumerateStore export missing\n");
    ok(GetEntry != NULL, "LhCatalogGetEntry export missing\n");
    ok(EnumerateDirectory != NULL, "LhCatalogEnumerateDirectory export missing\n");
    ok(IndexDirectory != NULL, "LhCatalogIndexDirectory export missing\n");
    ok(StoreRemove != NULL, "LhCatalogStoreRemove export missing\n");
    ok(SearchStore != NULL, "LhCatalogSearchStore export missing\n");
    ok(QueryStore != NULL, "LhCatalogQueryStore export missing\n");
    ok(PruneDirectory != NULL, "LhCatalogPruneDirectory export missing\n");
    ok(WatchDirectory != NULL, "LhCatalogWatchDirectory export missing\n");
    if (!StoreAppend || !EnumerateStore || !GetEntry || !EnumerateDirectory ||
        !IndexDirectory || !StoreRemove || !PruneDirectory || !WatchDirectory || !SearchStore || !QueryStore)
        goto Cleanup;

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

    if (!GetTempFileNameW(TempPath, L"lhd", 0, WorkDir)) {
        ok(FALSE, "Could not create temporary work directory path\n");
        goto Cleanup;
    }
    DeleteFileW(WorkDir);
    HaveWorkDir = CreateDirectoryW(WorkDir, NULL);
    ok(HaveWorkDir, "Could not create temporary work directory\n");
    if (!HaveWorkDir)
        goto Cleanup;

    if (!GetTempFileNameW(WorkDir, L"lhf", 0, FilePath)) {
        ok(FALSE, "Could not create temporary data file\n");
        goto Cleanup;
    }
    HaveFile = GetFileAttributesW(FilePath) != INVALID_FILE_ATTRIBUTES;
    ok(HaveFile, "Temporary data file was not created\n");
    if (!HaveFile)
        goto Cleanup;

    lstrcpynW(SubDir, WorkDir, MAX_PATH);
    if (lstrlenW(SubDir) + lstrlenW(L"\nested") >= MAX_PATH) {
        ok(FALSE, "Nested directory path is too long\n");
        goto Cleanup;
    }
    lstrcatW(SubDir, L"\nested");
    HaveSubDir = CreateDirectoryW(SubDir, NULL);
    ok(HaveSubDir, "Could not create nested test directory\n");
    if (!HaveSubDir)
        goto Cleanup;

    lstrcpynW(NestedFile, SubDir, MAX_PATH);
    if (lstrlenW(NestedFile) + lstrlenW(L"\\child.tmp") >= MAX_PATH) {
        ok(FALSE, "Nested test file path is too long\n");
        goto Cleanup;
    }
    lstrcatW(NestedFile, L"\\child.tmp");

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

    File = CreateFileW(NestedFile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    ok(File != INVALID_HANDLE_VALUE, "Could not open nested test file\n");
    if (File == INVALID_HANDLE_VALUE)
        goto Cleanup;
    HaveNestedFile = TRUE;
    Written = 0;
    ok(WriteFile(File, "nested", 6, &Written, NULL) && Written == 6,
       "Could not write nested test data\n");
    CloseHandle(File);
    if (Written != 6)
        goto Cleanup;

    if (!GetEntry(FilePath, &Entry)) {
        ok(FALSE, "LhCatalogGetEntry failed: %lu\n", GetLastError());
        goto Cleanup;
    }
    if (!GetEntry(NestedFile, &NestedEntry)) {
        ok(FALSE, "LhCatalogGetEntry for nested file failed: %lu\n", GetLastError());
        goto Cleanup;
    }
    ok(Entry.Path[0] != UNICODE_NULL && Entry.Size == 12,
       "Metadata path or size is incorrect\n");
    ok(NestedEntry.Path[0] != UNICODE_NULL && NestedEntry.Size == 6,
       "Nested metadata path or size is incorrect\n");

    ok(StoreAppend(StorePath, &Entry), "First append failed: %lu\n", GetLastError());
    ok(StoreAppend(StorePath, &Entry), "Second append failed: %lu\n", GetLastError());
    ok(EnumerateStore(StorePath, CountEntry, &Count) == 2,
       "Expected two stored entries\n");
    ok(Count == 2, "Callback saw %lu entries\n", Count);

    ok(SearchStore(StorePath, Entry.Name, CountEntry, &SearchCount) == 2,
       "Expected two search matches\n");
    ok(SearchCount == 2, "Search callback saw %lu entries\n", SearchCount);

    ok(EnumerateStore(StorePath, StopAfterOne, &StopCount) == 1,
       "Enumeration callback stop was not honored\n");
    ok(StopCount == 1, "Stop callback saw %lu entries\n", StopCount);

    ok(EnumerateDirectory(WorkDir, CountEntry, &DirectoryCount) != (DWORD)-1,
       "Directory enumeration failed: %lu\n", GetLastError());
    ok(DirectoryCount == 2, "Expected one file and one directory, got %lu\n", DirectoryCount);

    ok(IndexDirectory(StorePath, WorkDir, TRUE, &Indexed),
       "Recursive indexing failed: %lu\n", GetLastError());
    ok(Indexed == 3, "Expected three indexed entries, got %lu\n", Indexed);

    SearchCount = 0;
    ok(SearchStore(StorePath, Entry.Name, CountEntry, &SearchCount) == 1,
       "Expected one current search result after upsert\n");
    ok(SearchCount == 1, "Search callback saw %lu entries after indexing\n", SearchCount);
    SearchCount = 0;
    ok(SearchStore(StorePath, NestedEntry.Name, CountEntry, &SearchCount) == 1,
       "Recursive indexing missed the nested file\n");
    ok(SearchCount == 1, "Nested search callback saw %lu entries\n", SearchCount);

    ZeroMemory(&Query, sizeof(Query));
    Query.Flags = LHCATALOG_QUERY_INCLUDE_FILES | LHCATALOG_QUERY_MIN_SIZE;
    Query.NameContains = NULL;
    Query.Extension = L".tmp";
    Query.PathPrefix = WorkDir;
    Query.MinimumSize = 10;
    QueryCount = 0;
    ok(QueryStore(StorePath, &Query, CountEntry, &QueryCount) == 1,
       "Structured query should return only the matching file\n");
    ok(QueryCount == 1, "Structured query callback saw %lu entries\n", QueryCount);

    Query.Flags = LHCATALOG_QUERY_INCLUDE_DIRECTORIES;
    Query.NameContains = NULL;
    Query.Extension = NULL;
    Query.MinimumSize = 0;
    QueryCount = 0;
    ok(QueryStore(StorePath, &Query, CountEntry, &QueryCount) == 1,
       "Directory-only query should return one directory\n");
    ok(QueryCount == 1, "Directory query callback saw %lu entries\n", QueryCount);

    Query.Flags = 0x80000000UL;
    SetLastError(ERROR_SUCCESS);
    ok(QueryStore(StorePath, &Query, CountEntry, &QueryCount) == (DWORD)-1 &&
       GetLastError() == ERROR_INVALID_PARAMETER,
       "Unknown query flags should be rejected\n");

    Query.Flags = LHCATALOG_QUERY_INCLUDE_FILES;
    Query.Extension = L"tmp";
    SetLastError(ERROR_SUCCESS);
    ok(QueryStore(StorePath, &Query, CountEntry, &QueryCount) == (DWORD)-1 &&
       GetLastError() == ERROR_INVALID_PARAMETER,
       "Extensions without a leading dot should be rejected\n");

    Query.Extension = NULL;
    Query.RequiredAttributes = FILE_ATTRIBUTE_HIDDEN;
    Query.ExcludedAttributes = FILE_ATTRIBUTE_HIDDEN;
    SetLastError(ERROR_SUCCESS);
    ok(QueryStore(StorePath, &Query, CountEntry, &QueryCount) == (DWORD)-1 &&
       GetLastError() == ERROR_INVALID_PARAMETER,
       "Conflicting required and excluded attributes should be rejected\n");

    ok(StoreRemove(StorePath, NestedEntry.Path),
       "Could not remove nested entry from catalog: %lu\n", GetLastError());
    SearchCount = 0;
    ok(SearchStore(StorePath, NestedEntry.Name, CountEntry, &SearchCount) == 0,
       "Removed entry remained searchable\n");
    ok(SearchCount == 0, "Removed entry callback was invoked\n");

    Indexed = 0;
    ok(IndexDirectory(StorePath, WorkDir, TRUE, &Indexed),
       "Repeated indexing failed: %lu\n", GetLastError());
    ok(Indexed == 3, "Expected three entries on repeated indexing, got %lu\n", Indexed);
    SearchCount = 0;
    ok(SearchStore(StorePath, Entry.Name, CountEntry, &SearchCount) == 1,
       "Repeated indexing created duplicate records\n");
    ok(SearchCount == 1, "Search callback saw %lu entries after repeated indexing\n", SearchCount);
    SearchCount = 0;
    ok(SearchStore(StorePath, NestedEntry.Name, CountEntry, &SearchCount) == 1,
       "Repeated indexing failed to restore the nested entry\n");
    ok(SearchCount == 1, "Nested entry was not restored after reindexing\n");

    ok(DeleteFileW(FilePath), "Could not delete indexed file for prune test\n");
    Indexed = 0;
    ok(PruneDirectory(StorePath, WorkDir, &Indexed),
       "Catalog prune failed: %lu\n", GetLastError());
    ok(Indexed == 1, "Expected one stale record removed, got %lu\n", Indexed);
    SearchCount = 0;
    ok(SearchStore(StorePath, Entry.Name, CountEntry, &SearchCount) == 0,
       "Pruned file remained searchable\n");
    ok(SearchCount == 0, "Pruned file callback was invoked\n");

    ZeroMemory(&WatchContext, sizeof(WatchContext));
    WatchContext.Watch = WatchDirectory;
    lstrcpynW(WatchContext.StorePath, StorePath, MAX_PATH);
    lstrcpynW(WatchContext.Directory, WorkDir, MAX_PATH);
    StopEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    ok(StopEvent != NULL, "Could not create watcher stop event\n");
    if (StopEvent) {
        WatchContext.StopEvent = StopEvent;
        WatchThread = CreateThread(NULL, 0, RunCatalogWatcher, &WatchContext, 0, NULL);
        ok(WatchThread != NULL, "Could not start catalog watcher thread\n");
    }
    if (WatchThread) {
        Sleep(300);
        lstrcpynW(WatchFile, WorkDir, MAX_PATH);
        if (lstrlenW(WatchFile) + lstrlenW(L"\\watch.tmp") < MAX_PATH) {
            lstrcatW(WatchFile, L"\\watch.tmp");
            File = CreateFileW(WatchFile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, NULL);
            ok(File != INVALID_HANDLE_VALUE, "Could not create watcher test file\n");
            if (File != INVALID_HANDLE_VALUE) {
                HaveWatchFile = TRUE;
                Written = 0;
                ok(WriteFile(File, "watch", 5, &Written, NULL) && Written == 5,
                   "Could not write watcher test file\n");
                CloseHandle(File);
                SearchCount = 0;
                for (Indexed = 0; Indexed < 50; ++Indexed) {
                    SearchCount = 0;
                    SearchStore(StorePath, L"watch.tmp", CountEntry, &SearchCount);
                    if (SearchCount == 1)
                        break;
                    Sleep(100);
                }
                ok(SearchCount == 1, "Watcher did not index newly created file\n");

                File = CreateFileW(WatchFile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, NULL);
                ok(File != INVALID_HANDLE_VALUE, "Could not reopen watcher test file\n");
                if (File != INVALID_HANDLE_VALUE) {
                    Written = 0;
                    ok(WriteFile(File, "modified-data", 13, &Written, NULL) && Written == 13,
                       "Could not modify watcher test file\n");
                    CloseHandle(File);
                }
                for (Indexed = 0; Indexed < 50; ++Indexed) {
                    ZeroMemory(&WatchSize, sizeof(WatchSize));
                    SearchStore(StorePath, L"watch.tmp", CaptureEntrySize, &WatchSize);
                    if (WatchSize.Count == 1 && WatchSize.Size == 13)
                        break;
                    Sleep(100);
                }
                ok(WatchSize.Count == 1 && WatchSize.Size == 13,
                   "Watcher did not refresh modified file metadata\n");

                lstrcpynW(RenamedWatchFile, WorkDir, MAX_PATH);
                if (lstrlenW(RenamedWatchFile) + lstrlenW(L"\\watch-renamed.tmp") < MAX_PATH) {
                    lstrcatW(RenamedWatchFile, L"\\watch-renamed.tmp");
                    if (MoveFileW(WatchFile, RenamedWatchFile)) {
                        HaveWatchFile = FALSE;
                        HaveRenamedWatchFile = TRUE;
                        for (Indexed = 0; Indexed < 50; ++Indexed) {
                            SearchCount = 0;
                            SearchStore(StorePath, L"watch-renamed.tmp", CountEntry, &SearchCount);
                            if (SearchCount == 1) break;
                            Sleep(100);
                        }
                        ok(SearchCount == 1, "Watcher did not index renamed file\n");
                        if (DeleteFileW(RenamedWatchFile)) {
                            HaveRenamedWatchFile = FALSE;
                            for (Indexed = 0; Indexed < 50; ++Indexed) {
                                SearchCount = 0;
                                SearchStore(StorePath, L"watch-renamed.tmp", CountEntry, &SearchCount);
                                if (SearchCount == 0) break;
                                Sleep(100);
                            }
                            ok(SearchCount == 0, "Watcher did not remove renamed file\n");
                        } else {
                            ok(FALSE, "Could not delete renamed watcher file\n");
                        }
                    } else {
                        ok(FALSE, "Could not rename watcher test file\n");
                    }
                } else {
                    ok(FALSE, "Renamed watcher path too long\n");
                }
            }
        } else {
            ok(FALSE, "Watcher test path too long\n");
        }
        SetEvent(StopEvent);
        ok(WaitForSingleObject(WatchThread, 5000) == WAIT_OBJECT_0,
           "Watcher thread did not stop\n");
        ok(WatchContext.Result, "Watcher did not stop cleanly: %lu\n", GetLastError());
        CloseHandle(WatchThread);
        WatchThread = NULL;
    }

Cleanup:
    if (WatchThread) {
        if (StopEvent) SetEvent(StopEvent);
        if (WaitForSingleObject(WatchThread, 5000) == WAIT_OBJECT_0)
            CloseHandle(WatchThread);
        else
            skip("Watcher thread did not exit during cleanup; leaving its handle open\n");
    }
    if (StopEvent) CloseHandle(StopEvent);
    if (HaveWatchFile) DeleteFileW(WatchFile);
    if (HaveRenamedWatchFile) DeleteFileW(RenamedWatchFile);
    if (HaveFile)
        DeleteFileW(FilePath);
    if (HaveNestedFile)
        DeleteFileW(NestedFile);
    if (HaveSubDir)
        RemoveDirectoryW(SubDir);
    if (HaveWorkDir)
        RemoveDirectoryW(WorkDir);
    if (HaveStore)
        DeleteFileW(StorePath);
    if (HaveBadStore)
        DeleteFileW(BadStorePath);
    FreeLibrary(Module);
}
