import "@stdlib/testing.arc"
import "@stdlib/json.arc"
import "@stdlib/net/http.arc"
import "@stdlib/csv.arc"
import "@stdlib/regex.arc"
import "@stdlib/base64.arc"
import "@stdlib/uuid.arc"
import "@stdlib/sqlite.arc"
import "@stdlib/toml.arc"
import "@stdlib/compression.arc"
import "@stdlib/process.arc"
import "@stdlib/io/path.arc"
import "@stdlib/io/fs.arc"

fn invalid_json() then json_parse("{") end
fn invalid_regex() then regex_match("(", "") end
fn invalid_url() then http_get("file:///invalid") end
fn invalid_base64() then base64_decode("!") end
assert_raises(invalid_json, "bad JSON")
assert_raises(invalid_regex, "bad regex")
assert_raises(invalid_url, "scheme validation")
assert_raises(invalid_base64, "base64 validation")
fn invalid_csv() then csv_parse("\"not closed") end
fn invalid_toml() then toml_parse("x = [") end
fn invalid_zip() then zip_write(path_join(argv[2], "bad.zip"), [["../bad", "x"]]) end
assert_raises(invalid_csv, "unterminated field")
assert_raises(invalid_toml, "invalid TOML")
assert_raises(invalid_zip, "ZIP traversal")
assert_true(json_stringify(json_parse("null")) == "null", "scalar JSON")
assert_true(json_stringify(json_parse("[]")) == "[]", "array")
assert_true(json_stringify(json_parse("{}")) == "{}", "object")
assert_true(base64_encode("f") == "Zg==" and base64_decode("Zm8=") == "fo", "padding")
assert_true(len_of(regex_find_all("", "аб")) == 3, "zero-width UTF matches")
assert_true(regex_replace("(ab)", "<$1>", "abc") == "<ab>c", "group references")
assert_true(csv_parse("a,,\r\nx,y,z")[0][2] == "", "empty field")
var config = toml_parse("[user]\nactive = true\nscores = [1,2]\ndate = 2024-02-29")
assert_true(json_get_value(json_get_value(config, "user"), "date") == "2024-02-29", "date")
var raw = "{\"a\":[true,false,{},[],null,1.5],\"b\":null}"
var data = json_parse(raw)
assert_true(typeof(data) == "JSONMap" and len_of(data.kv_pairs) == 2, "Arc JSONMap")
assert_true(json_has([["legacy", null]], "legacy"), "legacy pairs")
assert_true(json_stringify(data) == raw, "JSON round trip")
assert_true(json_has(data, "b") and not json_has(data, "c"), "null key")
assert_true(json_keys(data)[0] == "a", "keys")
assert_true(json_stringify(json_object([["x",1]])) == "{\"x\":1}", "object")
assert_true(json_get_value(toml_parse("key = 42"), "key") == 42, "TOML")
assert_true(regex_match("a+", "baa") and len_of(regex_find_all("[0-9]+", "1x22")) == 2, "regex")
assert_true(regex_replace("a+", "b", "aax") == "bx", "replace")
var rows = [["a,b", "line\nbreak", "quoted\""]]
assert_true(csv_parse(csv_stringify(rows))[0][1] == "line\nbreak", "CSV")
assert_true(base64_decode(base64_encode("Привет")) == "Привет", "UTF-8")
assert_true(len_of(uuid4()) == 36, "UUID")
var db = sqlite_open(":memory:")
sqlite_query(db, "CREATE TABLE t (v TEXT)", [])
sqlite_query(db, "INSERT INTO t VALUES (?)", ["it's safe"])
assert_true(sqlite_query(db, "SELECT v FROM t", [])[0][0] == "it's safe", "SQL")
fn unbound() then sqlite_query(db, "SELECT ?", []) end
assert_raises(unbound, "parameter count")
assert_true(sqlite_query(db, "SELECT ?, ?", [null, 9])[0][0] == null, "SQL null")
sqlite_close(db)
fn closed_db() then sqlite_query(db, "SELECT 1", []) end
assert_raises(closed_db, "closed handle")
fn timeout_process() then process_run([argv[1], "wait"], 0.1) end
assert_raises(timeout_process, "timeout")
var proc = process_run([argv[1], "echo", "x y"], 5)
assert_true(proc[0] == 7 and trim(proc[1]) == "x y" and proc[2] == "stderr", "argv and exit status")
var folder = path_join(argv[2], "data")
mkdir(folder)
var gz = path_join(folder, "hello.gz")
var archive = path_join(folder, "test.zip")
gzip_write(gz, "hello")
assert_true(gzip_read(gz) == "hello", "gzip")
zip_write(archive, [["a.txt", "hello"]])
assert_true(zip_read(archive, zip_names(archive)[0]) == "hello", "ZIP")
fn missing_member() then zip_read(archive, "unknown") end
assert_raises(missing_member, "missing ZIP member")
var reply = http_get(argv[3])
assert_true(reply.status == 200 and reply.body == "ok" and len_of(reply.headers) > 0, "HTTP GET")
assert_true(http_get(argv[3] + "/missing").status == 404, "HTTP status")
assert_true(http_post(argv[3], "echo").body == "echo", "HTTP POST")
print("Arc extras passed")
