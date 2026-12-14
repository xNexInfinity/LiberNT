# Longhorn Catalog (experimental)

Independent metadata catalog prototype for LiberNT. It uses Win32 filesystem APIs and does not alter NTFS or another filesystem format.

## API

- `LhCatalogGetEntry`: read metadata for one path.
- `LhCatalogEnumerateDirectory`: enumerate one directory level.
- `LhCatalogStoreAppend`: append a metadata snapshot to a persistent catalog file.
- `LhCatalogEnumerateStore`: read stored snapshots in insertion order.

The store has a magic value, format version, and fixed-size records. Appends are flushed before returning. Invalid headers, record signatures, versions, and truncated records are rejected. The file is append-only: this milestone does not yet update or delete old entries, detect filesystem changes, or deduplicate paths.

## Limitations

- No automatic background indexing or filesystem watcher.
- No query language, full-text search, relationship model, or WinFS-compatible disk format.
- The current store is a prototype serialization format, not yet a stable public format.
- An API test now exercises metadata lookup, two persistent appends, and enumeration; it has not yet been built or run.
- This is not Microsoft's original WinFS and contains no leaked source.
