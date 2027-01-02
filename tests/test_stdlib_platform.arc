import "@stdlib/testing.arc"
import "@stdlib/cli.arc"
import "@stdlib/io/fs.arc"
import "@stdlib/io/text.arc"
import "@stdlib/io/path.arc"
import "@stdlib/log.arc"
import "@stdlib/benchmark.arc"
import "@stdlib/color.arc"

fn noop() then return null end
fn invalid_date() then return parse_time("2025-02-29", "%Y-%m-%d") end
var suite = TestSuite()
suite.run(suite, "noop", noop)
suite.finish(suite)
assert_true(benchmark(noop, 3) >= 0, "benchmark")
assert_true(contains(red("color"), "color"), "ANSI")
var logger = Logger()
logger.log(logger, LOG_DEBUG, "hidden")
var cli = parse_args(["--a=hi=x", "--verbose", "--", "--raw"])
assert_true(cli.options.get(cli.options, "a") == "hi=x", "argument")
assert_true(cli.options.has(cli.options, "verbose") and cli.positional[0] == "--raw", "flags")
assert_true(len_of(get_args()) > 0, "argv")
assert_true(path_join("a", "b", "c") == "a/b/c", "join")
assert_true(path_normalize("/a/../b//./c") == "/b/c", "normalize")
assert_true(path_normalize("../../x") == "../../x", "parents")
assert_true(path_dirname("/file") == "/" and path_basename("a/b") == "b", "parts")
assert_true(path_ext("a.tar.gz") == ".gz" and path_ext(".hidden") == "", "ext")
assert_true(len_of(now()) == 19 and timestamp() > 0, "time")
assert_true(get_pid() > 0 and is_dir(get_cwd()), "process")
set_cwd(get_cwd())
setenv("ARC_TEST_VALUE", "hello")
assert_true(getenv("ARC_TEST_VALUE") == "hello", "env")
if get_os() != "Windows" then
  assert_raises(invalid_date, "bad date")
  var fmt = "%Y-%m-%d"
  assert_true(format_time(fmt, parse_time("2024-02-29", fmt)) == "2024-02-29", "time")
  var path = "arc-test-" + to_string(get_pid())
  assert_true(not fs_exists(path) and not fs_exists(path + ".copy") and not fs_exists(path + ".moved"), "temporary paths")
  write_text(path, "a\r\n")
  append_text(path, "\nb\n")
  assert_true(len_of(read_lines(path)) == 3 and read_lines(path)[1] == "", "lines")
  copy(path, path + ".copy")
  move(path + ".copy", path + ".moved")
  assert_true(file_size(path) == 6 and is_file(path), "size")
  assert_true(contains(list_dir("."), path), "list")
  assert_true(read_text(path) == read_text(path + ".moved"), "copy")
  fs_delete(path)
  fs_delete(path + ".moved")
end
print("test_stdlib_platform.arc passed")
