import "@stdlib/clib/platform.arc"
import "../string.arc"

fn read_lines(path) then
  var text = replace(read_text(path), "\r\n", "\n")
  if len_of(text) == 0 then return [] end
  var lines = split_string(text, "\n")
  if ends_with(text, "\n") then pop_list(lines) end
  return lines
end
