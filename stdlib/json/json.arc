import "./lexer.arc"
import "./parser.arc"

import "../properties.arc"

class JSONMap
  var length = 0
  var kv_pairs = []
end

fn to_json(str) then
  tokens = json_lexer(str)
  return json_parse_value(tokens, 0)[1]
end

fn json_get_value(map, key) then 
  if typeof(map) == "JSONMap" then map = map.kv_pairs end
  for kv in map then 
    if kv[0] == key then 
      return kv[1]
    end 
  end 

  return null
end 

fn json_has(pairs, key) then
  if typeof(pairs) == "JSONMap" then pairs = pairs.kv_pairs end
  for pair in pairs then
    if pair[0] == key then return true end
  end
  return false
end

fn json_keys(pairs) then
  var keys = []
  if typeof(pairs) == "JSONMap" then pairs = pairs.kv_pairs end
  for pair in pairs then append_list(keys, pair[0]) end
  return keys
end
