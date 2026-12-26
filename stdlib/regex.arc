import "@stdlib/clib/load.arc"

var _arcstd_regex = _arcstd_open("regex")
var regex_match = dl_sym(_arcstd_regex, "arcstd_matches", 2, false)
var regex_find_all = dl_sym(_arcstd_regex, "arcstd_findAll", 2, false)
var regex_replace = dl_sym(_arcstd_regex, "arcstd_substitute", 3, false)
