import "@stdlib/clib/load.arc"

var _arcstd_uuid = _arcstd_open("codecs")
var uuid4 = dl_sym(_arcstd_uuid, "arcstd_uuid4", 0, false)
