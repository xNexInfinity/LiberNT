#define LHCATALOG_BUILD
#include <windows.h>
#include <wchar.h>
#include "catalog.h"

#define LH_STORE_MAGIC 0x43484C4CUL
#define LH_RECORD_MAGIC 0x52484C43UL
#define LH_STORE_VERSION 2UL

#pragma pack(push, 4)
typedef struct _LH_STORE_HEADER {
    DWORD Magic;
    DWORD Version;
    DWORD HeaderSize;
} LH_STORE_HEADER;
typedef struct _LH_STORE_RECORD {
    DWORD Magic;
    DWORD RecordSize;
    LHCATALOG_ENTRY Entry;
} LH_STORE_RECORD;
#pragma pack(pop)

static HANDLE
LhAcquireStoreLock(LPCWSTR StorePath)
{
    WCHAR FullPath[MAX_PATH], MutexName[64];
    static const WCHAR HexDigits[] = L"0123456789ABCDEF";
    DWORD Length, Index, Hash = 2166136261UL;
    HANDLE Mutex;
    DWORD WaitResult;

    Length = GetFullPathNameW(StorePath, MAX_PATH, FullPath, NULL);
    if (!Length || Length >= MAX_PATH) {
        if (Length >= MAX_PATH) SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return NULL;
    }
    CharUpperBuffW(FullPath, Length);
    for (Index = 0; Index < Length; ++Index) {
        Hash ^= (BYTE)(FullPath[Index] & 0xFF);
        Hash *= 16777619UL;
        Hash ^= (BYTE)(FullPath[Index] >> 8);
        Hash *= 16777619UL;
    }
    lstrcpyW(MutexName, L"Local\\LiberNT.LonghornCatalog.");
    Index = (DWORD)lstrlenW(MutexName);
    {
        DWORD Digit;
        for (Digit = 0; Digit < 8; ++Digit)
            MutexName[Index + Digit] = HexDigits[(Hash >> ((7 - Digit) * 4)) & 0xF];
        MutexName[Index + 8] = UNICODE_NULL;
    }
    Mutex = CreateMutexW(NULL, FALSE, MutexName);
    if (!Mutex)
        return NULL;
    WaitResult = WaitForSingleObject(Mutex, INFINITE);
    if (WaitResult != WAIT_OBJECT_0 && WaitResult != WAIT_ABANDONED) {
        DWORD Error = GetLastError();
        CloseHandle(Mutex);
        SetLastError(Error);
        return NULL;
    }
    return Mutex;
}

static VOID
LhReleaseStoreLock(HANDLE Mutex)
{
    if (Mutex) {
        ReleaseMutex(Mutex);
        CloseHandle(Mutex);
    }
}

static BOOL
LhReadExact(HANDLE File, PVOID Buffer, DWORD Length, LPDWORD TotalRead)
{
    DWORD Total = 0, Part;
    if (TotalRead) *TotalRead = 0;
    while (Total < Length) {
        if (!ReadFile(File, (PBYTE)Buffer + Total, Length - Total, &Part, NULL))
            return FALSE;
        if (!Part) break;
        Total += Part;
    }
    if (TotalRead) *TotalRead = Total;
    return Total == Length;
}

static BOOL
LhWriteExact(HANDLE File, const VOID *Buffer, DWORD Length)
{
    DWORD Total = 0, Part;
    while (Total < Length) {
        if (!WriteFile(File, (const BYTE *)Buffer + Total, Length - Total, &Part, NULL))
            return FALSE;
        if (!Part) { SetLastError(ERROR_WRITE_FAULT); return FALSE; }
        Total += Part;
    }
    return TRUE;
}

static BOOL
LhCheckStore(HANDLE File, BOOL Create)
{
    LARGE_INTEGER Size;
    LH_STORE_HEADER Header;
    if (!GetFileSizeEx(File, &Size)) return FALSE;
    if (Size.QuadPart == 0) {
        if (!Create) { SetLastError(ERROR_FILE_INVALID); return FALSE; }
        Header.Magic = LH_STORE_MAGIC;
        Header.Version = LH_STORE_VERSION;
        Header.HeaderSize = sizeof(Header);
        return LhWriteExact(File, &Header, sizeof(Header)) && FlushFileBuffers(File);
    }
    if (Size.QuadPart < sizeof(Header) ||
        !LhReadExact(File, &Header, sizeof(Header), NULL)) {
        SetLastError(ERROR_FILE_INVALID);
        return FALSE;
    }
    if (Header.Magic != LH_STORE_MAGIC || Header.Version != LH_STORE_VERSION ||
        Header.HeaderSize != sizeof(Header)) {
        SetLastError(ERROR_REVISION_MISMATCH);
        return FALSE;
    }
    return TRUE;
}

static BOOL
LhValidEntry(const LHCATALOG_ENTRY *Entry)
{
    return Entry->Name[0] != UNICODE_NULL &&
           Entry->Name[LHCATALOG_NAME_MAX - 1] == UNICODE_NULL &&
           Entry->Path[0] != UNICODE_NULL &&
           Entry->Path[LHCATALOG_PATH_MAX - 1] == UNICODE_NULL;
}

static BOOL
LhValidateRecords(HANDLE File)
{
    LARGE_INTEGER Size, Position;
    LH_STORE_RECORD Record;
    if (!GetFileSizeEx(File, &Size)) return FALSE;
    if (Size.QuadPart < sizeof(LH_STORE_HEADER) ||
        ((Size.QuadPart - sizeof(LH_STORE_HEADER)) % sizeof(LH_STORE_RECORD)) != 0) {
        SetLastError(ERROR_FILE_INVALID);
        return FALSE;
    }
    Position.QuadPart = sizeof(LH_STORE_HEADER);
    if (!SetFilePointerEx(File, Position, NULL, FILE_BEGIN)) return FALSE;
    while (Position.QuadPart < Size.QuadPart) {
        if (!LhReadExact(File, &Record, sizeof(Record), NULL)) return FALSE;
        if (Record.Magic != LH_RECORD_MAGIC || Record.RecordSize != sizeof(Record) ||
            !LhValidEntry(&Record.Entry)) {
            SetLastError(ERROR_FILE_INVALID);
            return FALSE;
        }
        Position.QuadPart += sizeof(Record);
    }
    return TRUE;
}

BOOL WINAPI
LhCatalogStoreAppend(LPCWSTR StorePath, const LHCATALOG_ENTRY *Entry)
{
    HANDLE File, Lock;
    LARGE_INTEGER End;
    LH_STORE_RECORD Record;
    BOOL Result;
    if (!StorePath || !Entry || !StorePath[0]) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    if (!LhValidEntry(Entry)) {
        SetLastError(ERROR_INVALID_DATA);
        return FALSE;
    }
    Lock = LhAcquireStoreLock(StorePath);
    if (!Lock) return FALSE;
    File = CreateFileW(StorePath, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                       OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (File == INVALID_HANDLE_VALUE) {
        LhReleaseStoreLock(Lock);
        return FALSE;
    }
    Result = LhCheckStore(File, TRUE) && LhValidateRecords(File);
    if (Result) {
        End.QuadPart = 0;
        Result = SetFilePointerEx(File, End, NULL, FILE_END);
    }
    if (Result) {
        Record.Magic = LH_RECORD_MAGIC;
        Record.RecordSize = sizeof(Record);
        CopyMemory(&Record.Entry, Entry, sizeof(*Entry));
        Result = LhWriteExact(File, &Record, sizeof(Record)) && FlushFileBuffers(File);
    }
    CloseHandle(File);
    LhReleaseStoreLock(Lock);
    return Result;
}

static BOOL
LhCatalogRewrite(LPCWSTR StorePath, LPCWSTR EntryPath,
                 const LHCATALOG_ENTRY *Entry, BOOL Remove)
{
    WCHAR FullStorePath[MAX_PATH], FullEntryPath[MAX_PATH];
    WCHAR TempDirectory[MAX_PATH], TempPath[MAX_PATH], *Slash;
    DWORD PathLength, EntryPathLength, SourceError = ERROR_SUCCESS, Error = ERROR_SUCCESS;
    HANDLE Source = INVALID_HANDLE_VALUE, Target = INVALID_HANDLE_VALUE;
    HANDLE Lock = NULL;
    LARGE_INTEGER Size, Position;
    LH_STORE_HEADER Header;
    LH_STORE_RECORD Record;
    BOOL Result = FALSE, HaveTemp = FALSE;

    if (!StorePath || !StorePath[0] || !EntryPath || !EntryPath[0] ||
        (!Remove && (!Entry || !LhValidEntry(Entry)))) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    PathLength = GetFullPathNameW(StorePath, MAX_PATH, FullStorePath, NULL);
    if (PathLength == 0 || PathLength >= MAX_PATH) {
        if (PathLength >= MAX_PATH) SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return FALSE;
    }
    EntryPathLength = GetFullPathNameW(EntryPath, MAX_PATH, FullEntryPath, NULL);
    if (EntryPathLength == 0 || EntryPathLength >= MAX_PATH) {
        if (EntryPathLength >= MAX_PATH) SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return FALSE;
    }
    lstrcpynW(TempDirectory, FullStorePath, MAX_PATH);
    Slash = wcsrchr(TempDirectory, L'\\');
    if (!Slash) {
        SetLastError(ERROR_INVALID_NAME);
        return FALSE;
    }
    Slash[1] = UNICODE_NULL;
    if (!GetTempFileNameW(TempDirectory, L"lhu", 0, TempPath))
        return FALSE;
    HaveTemp = TRUE;
    Lock = LhAcquireStoreLock(FullStorePath);
    if (!Lock) {
        DeleteFileW(TempPath);
        return FALSE;
    }

    Source = CreateFileW(FullStorePath, GENERIC_READ, 0, NULL, OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL, NULL);
    if (Source == INVALID_HANDLE_VALUE)
        SourceError = GetLastError();
    Target = CreateFileW(TempPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, NULL);
    if (Target == INVALID_HANDLE_VALUE)
        goto Cleanup;

    Header.Magic = LH_STORE_MAGIC;
    Header.Version = LH_STORE_VERSION;
    Header.HeaderSize = sizeof(Header);
    if (Source == INVALID_HANDLE_VALUE) {
        if (SourceError != ERROR_FILE_NOT_FOUND && SourceError != ERROR_PATH_NOT_FOUND) {
            SetLastError(SourceError);
            goto Cleanup;
        }
        Result = LhWriteExact(Target, &Header, sizeof(Header));
        if (Result) {
            if (!Remove) {
                Record.Magic = LH_RECORD_MAGIC;
                Record.RecordSize = sizeof(Record);
                CopyMemory(&Record.Entry, Entry, sizeof(*Entry));
                Result = LhWriteExact(Target, &Record, sizeof(Record));
            }
        }
    } else {
        if (!LhCheckStore(Source, FALSE) || !LhValidateRecords(Source) ||
            !GetFileSizeEx(Source, &Size))
            goto Cleanup;
        if (!LhWriteExact(Target, &Header, sizeof(Header)))
            goto Cleanup;
        Position.QuadPart = sizeof(LH_STORE_HEADER);
        if (!SetFilePointerEx(Source, Position, NULL, FILE_BEGIN))
            goto Cleanup;
        while (Position.QuadPart < Size.QuadPart) {
            if (!LhReadExact(Source, &Record, sizeof(Record), NULL))
                goto Cleanup;
            if (CompareStringOrdinal(Record.Entry.Path, -1, FullEntryPath, -1, TRUE) != CSTR_EQUAL) {
                if (!LhWriteExact(Target, &Record, sizeof(Record)))
                    goto Cleanup;
            }
            Position.QuadPart += sizeof(Record);
        }
        if (!Remove) {
            Record.Magic = LH_RECORD_MAGIC;
            Record.RecordSize = sizeof(Record);
            CopyMemory(&Record.Entry, Entry, sizeof(*Entry));
            Result = LhWriteExact(Target, &Record, sizeof(Record));
        } else {
            Result = TRUE;
        }
    }

    if (Result)
        Result = FlushFileBuffers(Target);
Cleanup:
    if (!Result)
        Error = GetLastError();
    if (Source != INVALID_HANDLE_VALUE) CloseHandle(Source);
    if (Target != INVALID_HANDLE_VALUE) CloseHandle(Target);
    if (Result)
        Result = MoveFileExW(TempPath, FullStorePath,
                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!Result) {
        if (Result == FALSE && Error == ERROR_SUCCESS)
            Error = GetLastError();
        if (HaveTemp)
            DeleteFileW(TempPath);
        if (Error != ERROR_SUCCESS)
            SetLastError(Error);
    }
    LhReleaseStoreLock(Lock);
    return Result;
}

BOOL WINAPI
LhCatalogStoreUpsert(LPCWSTR StorePath, const LHCATALOG_ENTRY *Entry)
{
    LHCATALOG_ENTRY CanonicalEntry;
    DWORD Length;
    if (!Entry || !LhValidEntry(Entry)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    CopyMemory(&CanonicalEntry, Entry, sizeof(CanonicalEntry));
    Length = GetFullPathNameW(Entry->Path, LHCATALOG_PATH_MAX,
                              CanonicalEntry.Path, NULL);
    if (!Length || Length >= LHCATALOG_PATH_MAX) {
        if (Length >= LHCATALOG_PATH_MAX) SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return FALSE;
    }
    return LhCatalogRewrite(StorePath, CanonicalEntry.Path,
                            &CanonicalEntry, FALSE);
}

BOOL WINAPI
LhCatalogStoreRemove(LPCWSTR StorePath, LPCWSTR EntryPath)
{
    return LhCatalogRewrite(StorePath, EntryPath, NULL, TRUE);
}

DWORD WINAPI
LhCatalogEnumerateStore(LPCWSTR StorePath, LHCATALOG_ENUM_CALLBACK Callback, PVOID Context)
{
    HANDLE File, Lock;
    LH_STORE_RECORD *Records = NULL;
    LARGE_INTEGER Size, Position;
    DWORD RecordCount, Index, Count = 0;
    SIZE_T Bytes;
    BOOL Valid = FALSE;

    if (!StorePath || !Callback || !StorePath[0]) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return (DWORD)-1;
    }
    Lock = LhAcquireStoreLock(StorePath);
    if (!Lock) return (DWORD)-1;
    File = CreateFileW(StorePath, GENERIC_READ, FILE_SHARE_READ, NULL,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (File == INVALID_HANDLE_VALUE) {
        LhReleaseStoreLock(Lock);
        return (DWORD)-1;
    }
    if (!LhCheckStore(File, FALSE) || !LhValidateRecords(File) ||
        !GetFileSizeEx(File, &Size))
        goto Cleanup;
    RecordCount = (DWORD)((Size.QuadPart - sizeof(LH_STORE_HEADER)) /
                          sizeof(LH_STORE_RECORD));
    if ((ULONGLONG)RecordCount * sizeof(LH_STORE_RECORD) !=
        (ULONGLONG)(Size.QuadPart - sizeof(LH_STORE_HEADER))) {
        SetLastError(ERROR_FILE_TOO_LARGE);
        goto Cleanup;
    }
    Bytes = (SIZE_T)RecordCount * sizeof(LH_STORE_RECORD);
    if (RecordCount) {
        Records = (LH_STORE_RECORD *)HeapAlloc(GetProcessHeap(), 0, Bytes);
        if (!Records) {
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            goto Cleanup;
        }
    }
    Position.QuadPart = sizeof(LH_STORE_HEADER);
    if (!SetFilePointerEx(File, Position, NULL, FILE_BEGIN))
        goto Cleanup;
    for (Index = 0; Index < RecordCount; ++Index) {
        if (!LhReadExact(File, &Records[Index], sizeof(LH_STORE_RECORD), NULL))
            goto Cleanup;
    }
    Valid = TRUE;

Cleanup:
    {
        DWORD Error = GetLastError();
        CloseHandle(File);
        LhReleaseStoreLock(Lock);
        if (!Valid) {
            if (Records) HeapFree(GetProcessHeap(), 0, Records);
            SetLastError(Error);
            return (DWORD)-1;
        }
    }

    for (Index = 0; Index < RecordCount; ++Index) {
        ++Count;
        if (!Callback(&Records[Index].Entry, Context))
            break;
    }
    if (Records) HeapFree(GetProcessHeap(), 0, Records);
    return Count;
}

static BOOL
LhContainsInsensitive(LPCWSTR Text, LPCWSTR Needle)
{
    DWORD TextLength = (DWORD)lstrlenW(Text);
    DWORD NeedleLength = (DWORD)lstrlenW(Needle);
    DWORD Index;
    if (NeedleLength == 0) return TRUE;
    if (NeedleLength > TextLength) return FALSE;
    for (Index = 0; Index <= TextLength - NeedleLength; ++Index)
        if (CompareStringOrdinal(Text + Index, NeedleLength,
                                 Needle, NeedleLength, TRUE) == CSTR_EQUAL)
            return TRUE;
    return FALSE;
}

typedef struct _LH_SEARCH_CONTEXT {
    LPCWSTR Text;
    LHCATALOG_ENUM_CALLBACK Callback;
    PVOID Context;
    DWORD Matches;
} LH_SEARCH_CONTEXT;

static BOOL CALLBACK
LhSearchRecord(const LHCATALOG_ENTRY *Entry, PVOID Parameter)
{
    LH_SEARCH_CONTEXT *Search = (LH_SEARCH_CONTEXT *)Parameter;
    if (LhContainsInsensitive(Entry->Name, Search->Text) ||
        LhContainsInsensitive(Entry->Path, Search->Text)) {
        ++Search->Matches;
        return Search->Callback(Entry, Search->Context);
    }
    return TRUE;
}

DWORD WINAPI
LhCatalogSearchStore(LPCWSTR StorePath, LPCWSTR SearchText,
                     LHCATALOG_ENUM_CALLBACK Callback, PVOID Context)
{
    LH_SEARCH_CONTEXT Search;
    if (!SearchText || !SearchText[0] || !Callback) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return (DWORD)-1;
    }
    Search.Text = SearchText;
    Search.Callback = Callback;
    Search.Context = Context;
    Search.Matches = 0;
    {
        DWORD Result = LhCatalogEnumerateStore(StorePath, LhSearchRecord, &Search);
        return Result == (DWORD)-1 ? Result : Search.Matches;
    }
}
