import "./json/json.arc"
import "@stdlib/clib/load.arc"

var _arcstd_toml = _arcstd_open("structured")
var _toml_parse = dl_sym(_arcstd_toml, "arcstd_parseToml", 2, false)

fn toml_parse(text) then return _toml_parse(text, JSONMap) end
