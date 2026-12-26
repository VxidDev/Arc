import "./string.arc"
import "./list/tools.arc"

fn copy_list(items) then
  var output = []
  for item in items then append_list(output, item) end
  return output
end

fn reverse_list(items) then
  var output = []
  var i = len_of(items)
  while i > 0 then
    i = i - 1
    append_list(output, items[i])
  end
  return output
end

fn reverse(items) then return reverse_list(items) end

fn _list_less(left, right) then
  if typeof(left) == "string" then return string_compare(left, right) < 0 end
  if typeof(right) == "string" then RuntimeError("Cannot compare numbers with strings.") end
  return left < right
end

fn max_list(items) then
  if len_of(items) == 0 then RuntimeError("Empty list.") end
  var best = items[0]
  for item in items then
    if _list_less(best, item) then best = item end
  end
  return best
end

fn insert(items, idx, value) then
  var i = len_of(items)
  if typeof(idx) != "int" or idx < 0 or idx > i then RuntimeError("Invalid index.") end
  append_list(items, value)
  while i > idx then
    items[i] = items[i - 1]
    i = i - 1
  end
  items[idx] = value
  return items
end

fn remove(items, idx) then
  if typeof(idx) != "int" or idx < 0 or idx >= len_of(items) then RuntimeError("Invalid index.") end
  var value = items[idx]
  var i = idx
  while i + 1 < len_of(items) then
    items[i] = items[i + 1]
    i = i + 1
  end
  pop_list(items)
  return value
end

fn unique(items) then
  var output = []
  for item in items then
    if not contains(output, item) then append_list(output, item) end
  end
  return output
end

fn _flatten_into(items, output) then
  for item in items then
    if typeof(item) == "list" then
      _flatten_into(item, output)
    else
      append_list(output, item)
    end
  end
end

fn flatten(items) then
  var output = []
  _flatten_into(items, output)
  return output
end

# Stable merge sort, using one scratch buffer.
fn _sort_segment(items, buf, lo, hi) then
  if hi - lo < 2 then return null end
  var mid = to_int((lo + hi) / 2)
  _sort_segment(items, buf, lo, mid)
  _sort_segment(items, buf, mid, hi)
  var i = lo
  var j = mid
  var k = lo
  while k < hi then
    var take_left = j == hi
    if i < mid and j < hi then take_left = not _list_less(items[j], items[i]) end
    if take_left then
      buf[k] = items[i]
      i = i + 1
    else
      buf[k] = items[j]
      j = j + 1
    end
    k = k + 1
  end
  k = lo
  while k < hi then
    items[k] = buf[k]
    k = k + 1
  end
end

fn sort(items) then
  var output = copy_list(items)
  _sort_segment(output, copy_list(items), 0, len_of(items))
  return output
end
