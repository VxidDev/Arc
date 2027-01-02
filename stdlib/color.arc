fn ansi(text, code) then
  var esc = char_to_string(27) + "["
  return esc + to_string(code) + "m" + text + esc + "0m"
end

fn red(text) then return ansi(text, 31) end
fn green(text) then return ansi(text, 32) end
fn yellow(text) then return ansi(text, 33) end
fn blue(text) then return ansi(text, 34) end
