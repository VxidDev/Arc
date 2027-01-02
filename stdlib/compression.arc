import "@stdlib/clib/load.arc"

var _arcstd_compression = _arcstd_open("compression")
var gzip_write = dl_sym(_arcstd_compression, "arcstd_gzipWrite", 2, false)
var gzip_read = dl_sym(_arcstd_compression, "arcstd_gzipRead", 1, false)
var zip_write = dl_sym(_arcstd_compression, "arcstd_zipWrite", 2, false)
var zip_read = dl_sym(_arcstd_compression, "arcstd_zipRead", 2, false)
var zip_names = dl_sym(_arcstd_compression, "arcstd_zipNames", 1, false)
