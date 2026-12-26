import "__core"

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
