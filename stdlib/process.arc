import "@stdlib/clib/load.arc"

var _arcstd_process = _arcstd_open("process")
var process_run = dl_sym(_arcstd_process, "arcstd_runProcess", 2, false)
