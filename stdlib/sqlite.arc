import "@stdlib/clib/load.arc"

var _arcstd_sqlite = _arcstd_open("sqlite")
var sqlite_open = dl_sym(_arcstd_sqlite, "arcstd_openDb", 1, false)
var sqlite_query = dl_sym(_arcstd_sqlite, "arcstd_query", 3, false)
var sqlite_close = dl_sym(_arcstd_sqlite, "arcstd_closeDb", 1, false)
