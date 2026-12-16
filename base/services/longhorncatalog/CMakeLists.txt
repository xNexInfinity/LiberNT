add_library(longhorncatalog MODULE
    catalog.c
    catalog_store.c
    catalog_index.c
    catalog_watch.c
    catalog_query.c
    catalog.rc)

set_module_type(longhorncatalog win32dll UNICODE)
add_importlibs(longhorncatalog kernel32 msvcrt ntdll)
add_cd_file(TARGET longhorncatalog DESTINATION reactos/system32 FOR all)
