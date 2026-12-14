#define LHCATALOG_BUILD
#include <windows.h>
#include "catalog.h"

#define LH_WATCH_BUFFER_SIZE 65536

static BOOL
LhWatchBuildPath(LPCWSTR Root, DWORD RootLength,
                 const WCHAR *RelativeName, DWORD RelativeLength,
                 LPWSTR FullPath)
{
    DWORD Needed = RootLength + RelativeLength + 1;
    if (Needed > LHCATALOG_PATH_MAX) {
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return FALSE;
    }
    CopyMemory(FullPath, Root, RootLength * sizeof(WCHAR));
    CopyMemory(FullPath + RootLength, RelativeName, RelativeLength * sizeof(WCHAR));
    FullPath[RootLength + RelativeLength] = UNICODE_NULL;
    return TRUE;
}

static BOOL
LhWatchUpdatePath(LPCWSTR StorePath, LPCWSTR FullPath, DWORD Action, BOOL Recursive)
{
    DWORD Attributes;
    LHCATALOG_ENTRY Entry;
    if (Action == FILE_ACTION_REMOVED || Action == FILE_ACTION_RENAMED_OLD_NAME) {
        if (!LhCatalogStoreRemove(StorePath, FullPath))
            return FALSE;
        Attributes = GetFileAttributesW(FullPath);
        if (Attributes == INVALID_FILE_ATTRIBUTES) {
            DWORD Error = GetLastError();
            if (Error == ERROR_FILE_NOT_FOUND || Error == ERROR_PATH_NOT_FOUND)
                return LhCatalogPruneDirectory(StorePath, FullPath, NULL);
            SetLastError(Error);
            return FALSE;
        }
        return TRUE;
    }

    if (!LhCatalogGetEntry(FullPath, &Entry)) {
        DWORD Error = GetLastError();
        if (Error == ERROR_FILE_NOT_FOUND || Error == ERROR_PATH_NOT_FOUND) {
            return LhCatalogStoreRemove(StorePath, FullPath);
        }
        SetLastError(Error);
        return FALSE;
    }
    if (!LhCatalogStoreUpsert(StorePath, &Entry))
        return FALSE;
    if (Recursive && Entry.IsDirectory &&
        !(Entry.Attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        DWORD Indexed;
        return LhCatalogIndexDirectory(StorePath, FullPath, TRUE, &Indexed);
    }
    return TRUE;
}

BOOL WINAPI
LhCatalogWatchDirectory(LPCWSTR StorePath, LPCWSTR Directory,
                        HANDLE StopEvent, BOOL Recursive)
{
    WCHAR Root[LHCATALOG_PATH_MAX];
    BYTE Buffer[LH_WATCH_BUFFER_SIZE];
    DWORD RootLength, BytesReturned;
    HANDLE DirectoryHandle, ChangeEvent, WaitHandles[2];
    OVERLAPPED Overlapped;
    BOOL Result = FALSE;

    if (!StorePath || !StorePath[0] || !Directory || !Directory[0] ||
        !StopEvent || StopEvent == INVALID_HANDLE_VALUE) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    RootLength = GetFullPathNameW(Directory, LHCATALOG_PATH_MAX, Root, NULL);
    if (!RootLength || RootLength >= LHCATALOG_PATH_MAX - 2) {
        if (RootLength >= LHCATALOG_PATH_MAX - 2)
            SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return FALSE;
    }
    if (Root[RootLength - 1] != L'\\' && Root[RootLength - 1] != L'/') {
        Root[RootLength++] = L'\\';
        Root[RootLength] = UNICODE_NULL;
    }

    DirectoryHandle = CreateFileW(Root, FILE_LIST_DIRECTORY,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
        OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, NULL);
    if (DirectoryHandle == INVALID_HANDLE_VALUE)
        return FALSE;
    ChangeEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!ChangeEvent) {
        CloseHandle(DirectoryHandle);
        return FALSE;
    }
    WaitHandles[0] = StopEvent;
    WaitHandles[1] = ChangeEvent;

    {
        DWORD Indexed, Removed;
        if (!LhCatalogIndexDirectory(StorePath, Root, Recursive, &Indexed) ||
            !LhCatalogPruneDirectory(StorePath, Root, &Removed))
            goto Cleanup;
    }

    for (;;) {
        DWORD WaitResult;
        DWORD Filter = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                       FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE |
                       FILE_NOTIFY_CHANGE_CREATION | FILE_NOTIFY_CHANGE_ATTRIBUTES;
        ZeroMemory(&Overlapped, sizeof(Overlapped));
        Overlapped.hEvent = ChangeEvent;
        ResetEvent(ChangeEvent);
        if (!ReadDirectoryChangesW(DirectoryHandle, Buffer, sizeof(Buffer), Recursive,
                                   Filter, NULL, &Overlapped, NULL)) {
            if (GetLastError() != ERROR_IO_PENDING)
                break;
        }
        WaitResult = WaitForMultipleObjects(2, WaitHandles, FALSE, INFINITE);
        if (WaitResult == WAIT_OBJECT_0) {
            CancelIoEx(DirectoryHandle, &Overlapped);
            GetOverlappedResult(DirectoryHandle, &Overlapped, &BytesReturned, TRUE);
            Result = TRUE;
            break;
        }
        if (WaitResult != WAIT_OBJECT_0 + 1)
            break;
        if (!GetOverlappedResult(DirectoryHandle, &Overlapped, &BytesReturned, FALSE)) {
            DWORD Error = GetLastError();
            if (Error == ERROR_NOTIFY_ENUM_DIR) {
                DWORD Indexed, Removed;
                if (!LhCatalogIndexDirectory(StorePath, Root, Recursive, &Indexed) ||
                    !LhCatalogPruneDirectory(StorePath, Root, &Removed))
                    break;
                continue;
            }
            SetLastError(Error);
            break;
        }

        if (BytesReturned) {
            DWORD Offset = 0;
            for (;;) {
                FILE_NOTIFY_INFORMATION *Notify;
                WCHAR FullPath[LHCATALOG_PATH_MAX];
                DWORD NameChars;
                if (Offset > BytesReturned ||
                    BytesReturned - Offset < sizeof(FILE_NOTIFY_INFORMATION)) {
                    SetLastError(ERROR_INVALID_DATA);
                    goto Cleanup;
                }
                Notify = (FILE_NOTIFY_INFORMATION *)(Buffer + Offset);
                if ((Notify->FileNameLength % sizeof(WCHAR)) != 0 ||
                    Notify->FileNameLength > BytesReturned - Offset -
                                             FIELD_OFFSET(FILE_NOTIFY_INFORMATION, FileName)) {
                    SetLastError(ERROR_INVALID_DATA);
                    goto Cleanup;
                }
                NameChars = Notify->FileNameLength / sizeof(WCHAR);
                if (!LhWatchBuildPath(Root, RootLength, Notify->FileName,
                                      NameChars, FullPath) ||
                    !LhWatchUpdatePath(StorePath, FullPath, Notify->Action, Recursive))
                    goto Cleanup;
                if (!Notify->NextEntryOffset)
                    break;
                if (Notify->NextEntryOffset < FIELD_OFFSET(FILE_NOTIFY_INFORMATION, FileName) ||
                    Notify->NextEntryOffset > BytesReturned - Offset) {
                    SetLastError(ERROR_INVALID_DATA);
                    goto Cleanup;
                }
                Offset += Notify->NextEntryOffset;
            }
        }
    }

Cleanup:
    CloseHandle(ChangeEvent);
    CloseHandle(DirectoryHandle);
    return Result;
}
