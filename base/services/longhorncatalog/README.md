# Longhorn Catalog (experimental)

This module is an independent, Longhorn-inspired metadata catalog prototype for LiberNT. It uses the host filesystem APIs and does not modify NTFS or any other filesystem format.

## Current API

Include catalog.h and link against the built longhorncatalog module.

- LhCatalogGetEntry(path, entry): obtains a single file or directory's name, size, creation time, last-write time, attributes, and directory flag.
- LhCatalogEnumerateDirectory(path, callback, context): enumerates one directory level and passes the same metadata to the callback.

Both functions are exported from the module. A failed operation returns FALSE or (DWORD)-1; call GetLastError() for the Win32 error. Returning FALSE from the enumeration callback stops enumeration normally.

## Limitations

- Enumeration is non-recursive.
- The current implementation uses the classic MAX_PATH search buffer.
- No persistent database, background watcher, full-text search, relationship model, or WinFS-compatible on-disk format exists yet.
- This is not Microsoft's original WinFS and does not contain leaked source.

## Next milestones

1. Add tests for file metadata, directories, empty directories, and callback cancellation.
2. Replace the fixed-size enumeration path with dynamically sized paths.
3. Add a persistent, versioned catalog store with atomic updates.
4. Add a query API and a background change-notification worker.
