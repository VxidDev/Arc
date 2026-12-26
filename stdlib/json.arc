import "./json/json.arc"
import "@stdlib/clib/load.arc"

var _arcstd_json = _arcstd_open("structured")
var _json_parse = dl_sym(_arcstd_json, "arcstd_parseJson", 2, false)
var json_stringify = dl_sym(_arcstd_json, "arcstd_writeJson", 1, false)
var _json_object = dl_sym(_arcstd_json, "arcstd_makeObject", 2, false)

fn json_parse(text) then return _json_parse(text, JSONMap) end
fn json_object(pairs) then return _json_object(pairs, JSONMap) end
