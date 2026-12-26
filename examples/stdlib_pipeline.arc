import "@stdlib/functional.arc"
import "@stdlib/collections.arc"

var counts = Map()
var words = map(split_string("Arc arc vm", " "), lower)
for word in words then
  if not counts.has(counts, word) then counts.put(counts, word, 0) end
  counts.put(counts, word, counts.get(counts, word) + 1)
end

for key in sort(counts.keys(counts)) then
  print(key, counts.get(counts, key))
end
