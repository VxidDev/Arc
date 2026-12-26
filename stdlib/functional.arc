fn map(items, transform) then
  var output = []
  for item in items then append_list(output, transform(item)) end
  return output
end

fn filter(items, predicate) then
  var output = []
  for item in items then
    if predicate(item) then append_list(output, item) end
  end
  return output
end

fn reduce(items, combine, initial) then
  var result = initial
  for item in items then result = combine(result, item) end
  return result
end

fn any(items, predicate) then
  for item in items then
    if predicate(item) then return true end
  end
  return false
end

fn all(items, predicate) then
  for item in items then
    if not predicate(item) then return false end
  end
  return true
end

fn find(items, predicate) then
  for item in items then
    if predicate(item) then return item end
  end
  return null
end

fn zip(left, right) then
  var result = []
  var i = 0
  while i < len_of(left) and i < len_of(right) then
    append_list(result, [left[i], right[i]])
    i = i + 1
  end
  return result
end

fn enumerate(items) then
  return zip(range(0, len_of(items)), items)
end
