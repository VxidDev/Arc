import "../string.arc"

var path_join = dl_sym(_arcstd_core, "arcstd_pathJoin", 1, true)

fn path_normalize(path) then
  var absolute = starts_with(path, "/")
  var parts = []
  for part in split_string(path, "/") then
    if part == "" or part == "." then continue end
    if part == ".." then
      var n = len_of(parts)
      if n > 0 then
        if parts[n - 1] != ".." then
          pop_list(parts)
          continue
        end
      end
      if absolute then continue end
    end
    append_list(parts, part)
  end
  if absolute then return "/" + join(parts, "/") end
  if len_of(parts) == 0 then return "." end
  return join(parts, "/")
end

fn path_basename(path) then
  var parts = split_string(path_normalize(path), "/")
  return parts[len_of(parts) - 1]
end

fn path_dirname(path) then
  var full = path_normalize(path)
  var n = len_of(full) - len_of(path_basename(full))
  if n == 0 then return "." end
  if n == 1 then return "/" end
  return substring(full, 0, n - 1)
end

fn path_ext(path) then
  var name = path_basename(path)
  var i = len_of(name) - 1
  if name == ".." then return "" end
  while i > 0 then
    if name[i] == "." then return substring(name, i, len_of(name)) end
    i = i - 1
  end
  return ""
end
