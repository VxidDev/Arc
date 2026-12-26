import "@stdlib/clib/load.arc"

var _arcstd_core = _arcstd_open("core")
var substring = dl_sym(_arcstd_core, "arcstd_slice", 3, false)
var upper = dl_sym(_arcstd_core, "arcstd_upper", 1, false)
var lower = dl_sym(_arcstd_core, "arcstd_lower", 1, false)
var trim = dl_sym(_arcstd_core, "arcstd_trim", 1, false)
var string_compare = dl_sym(_arcstd_core, "arcstd_compareStrings", 2, false)
var string_index = dl_sym(_arcstd_core, "arcstd_search", 2, false)
var replace = dl_sym(_arcstd_core, "arcstd_replace", 3, false)
var join = dl_sym(_arcstd_core, "arcstd_join", 2, false)

fn starts_with(text, prefix) then
  return string_index(text, prefix) == 0
end

fn ends_with(text, suffix) then
  var offset = len_of(text) - len_of(suffix)
  if offset < 0 then return false end
  return substring(text, offset, len_of(text)) == suffix
end

fn index_of(items, value) then
  if typeof(items) == "string" then return string_index(items, value) end
  var i = 0
  for item in items then
    if item == value then return i end
    i = i + 1
  end
  return -1
end

fn contains(items, value) then
  return index_of(items, value) >= 0
end
