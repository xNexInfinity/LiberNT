# Longhorn-inspired metadata catalog

Independent metadata catalog component for LiberNT. It uses Win32 filesystem APIs and does not alter NTFS, introduce a new on-disk filesystem, or claim compatibility with Microsoft's original WinFS.

## Implemented API

- `LhCatalogGetEntry`: read file/directory metadata and its canonical path.
- `LhCatalogEnumerateDirectory`: enumerate one directory level.
- `LhCatalogStoreAppend`: append a historical metadata snapshot.
- `LhCatalogStoreUpsert`: atomically replace the stored record for a path.
- `LhCatalogStoreRemove`: atomically remove a stored path.
- `LhCatalogEnumerateStore`: enumerate validated persistent records.
- `LhCatalogSearchStore`: case-insensitive substring search over names and paths.

- `LhCatalogQueryStore`: filter records by name substring, exact file extension, path prefix, file/directory kind, required or excluded attributes, inclusive size bounds, and inclusive last-write-time bounds. Query fields are opt-in through flags; an unset file-kind mask includes both files and directories. Unknown flags, conflicting required/excluded attributes, malformed extensions, oversized path prefixes, and inverted ranges are rejected with `ERROR_INVALID_PARAMETER`.

Example query:
```c
LHCATALOG_QUERY Query = {0};
Query.Flags = LHCATALOG_QUERY_INCLUDE_FILES |
              LHCATALOG_QUERY_MIN_SIZE |
              LHCATALOG_QUERY_MAX_SIZE;
Query.NameContains = L".txt";
Query.MinimumSize = 1024;
Query.MaximumSize = 1024 * 1024;
LhCatalogQueryStore(StorePath, &Query, Callback, Context);
```

- `LhCatalogIndexDirectory`: index a directory tree recursively or one level; reparse points are not traversed.
- `LhCatalogPruneDirectory`: remove stale records below a directory when their paths no longer exist.
- `LhCatalogWatchDirectory`: maintain a live catalog using asynchronous directory change notifications; the caller supplies a stop event.

The persistent format uses a versioned header, fixed-size records, and explicit 4-byte structure packing so the record layout does not depend on the compiler's default 64-bit alignment. Reads validate the header, record signatures, sizes, and string termination. Upserts and removals rewrite a temporary file in the same directory and replace the old catalog only after flushing the new file. A named mutex serializes catalog reads and writes; enumeration snapshots records before invoking callbacks so callbacks do not run while the store lock is held.

## Format compatibility

The catalog format is currently version 2. It is an experimental format, not a stable public contract. Version 1 files are rejected rather than interpreted using the new entry layout; back up or remove old experimental catalog files before testing this version.

## Current boundaries

- This is a metadata catalog layered over existing filesystems, not an NTFS driver or a replacement filesystem.
- Indexing can be explicit or maintained by a caller-owned watcher thread. The library does not install or manage a system service; applications must start and stop the watcher.
- Search is a case-insensitive substring scan, not a full-text index or query language.
- An indexing failure can leave a partially updated catalog; transactions across an entire directory tree are not implemented.
- The catalog does not yet provide relationships, security descriptors, alternate streams, or recovery from a damaged catalog.
- The watcher is a caller-managed blocking API, not a Windows service; applications must provide a stop event and manage its thread lifetime.
- A recursive index operation is bounded to 64 directory levels and skips reparse points to avoid traversal loops.
- API regression tests cover metadata lookup, persistence, enumeration, search, callback cancellation, recursive nested indexing, path removal, stale-record pruning, repeated-index deduplication, and live create/modify/rename/delete notifications. They still need a real build and runtime execution.

This implementation is independent work. It does not contain leaked Microsoft source and is not the original WinFS.
