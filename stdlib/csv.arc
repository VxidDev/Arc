import "@stdlib/clib/load.arc"

var _arcstd_csv = _arcstd_open("codecs")
var csv_parse = dl_sym(_arcstd_csv, "arcstd_parseCsv", 1, false)
var csv_stringify = dl_sym(_arcstd_csv, "arcstd_writeCsv", 1, false)
