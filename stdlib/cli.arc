import "./sys.arc"
import "./collections/map.arc"

class Arguments
  var options = Map()
  var positional = []
end

fn parse_args(args) then
  var result = Arguments()
  var flags = true
  for arg in args then
    if flags and arg == "--" then
      flags = false
    elif flags and starts_with(arg, "--") then
      var pos = string_index(arg, "=")
      if pos < 0 then
        result.options.put(result.options, substring(arg, 2, len_of(arg)), true)
      else
        if pos == 2 then RuntimeError("Empty option name.") end
        result.options.put(result.options, substring(arg, 2, pos), substring(arg, pos + 1, len_of(arg)))
      end
    else
      append_list(result.positional, arg)
    end
  end
  return result
end
