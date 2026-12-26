import "@stdlib/clib/load.arc"

var _arcstd_platform = _arcstd_open("platform")
var get_pid = dl_sym(_arcstd_platform, "arcstd_pid", 0, false)
var get_cwd = dl_sym(_arcstd_platform, "arcstd_cwd", 0, false)
var set_cwd = dl_sym(_arcstd_platform, "arcstd_changeDir", 1, false)
var setenv = dl_sym(_arcstd_platform, "arcstd_setEnv", 2, false)
var mkdir = dl_sym(_arcstd_platform, "arcstd_makeDir", 1, false)
var move = dl_sym(_arcstd_platform, "arcstd_moveFile", 2, false)
var _file_kind = dl_sym(_arcstd_platform, "arcstd_fileKind", 1, false)
var file_size = dl_sym(_arcstd_platform, "arcstd_fileSize", 1, false)
var read_text = dl_sym(_arcstd_platform, "arcstd_readText", 1, false)
var write_text = dl_sym(_arcstd_platform, "arcstd_overwrite", 2, false)
var append_text = dl_sym(_arcstd_platform, "arcstd_appendText", 2, false)
var timestamp = dl_sym(_arcstd_platform, "arcstd_timestamp", 0, false)
var format_time = dl_sym(_arcstd_platform, "arcstd_formatTime", 2, false)
if get_os() != "Windows" then
  var parse_time = dl_sym(_arcstd_platform, "arcstd_parseTime", 2, false)
  var copy = dl_sym(_arcstd_platform, "arcstd_copyPath", 2, false)
  var list_dir = dl_sym(_arcstd_platform, "arcstd_listDir", 1, false)
end
