import "@stdlib/clib/load.arc"

var _arcstd_base64 = _arcstd_open("codecs")
var base64_encode = dl_sym(_arcstd_base64, "arcstd_encode64", 1, false)
var base64_decode = dl_sym(_arcstd_base64, "arcstd_decode64", 1, false)
