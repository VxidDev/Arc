import "__c_tools"
import "__lib_tools"
import "__sys"

# Keep the handle alive as long as Arc can call any of its symbols.
fn _arcstd_open(name) then
  var suffix = ".so"
  if get_os() == "MacOS" then suffix = ".dylib" end
  if get_os() == "Windows" then suffix = ".dll" end
  var path = stdlib_path() + "/clib/libarcstd_" + name + suffix
  try
    return dl_open(path)
  catch err then
    RuntimeError("Cannot load " + path + ": " + to_string(err))
  end
end
