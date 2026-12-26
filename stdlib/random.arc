import "__random"
import "./list.arc"

var seed = dl_sym(_arcstd_core, "arcstd_seed", 1, false)

fn choice(items) then
  return items[randint(len_of(items))]
end

fn uniform(lo, hi) then
  return lo + (hi - lo) * (randint(9007199254740992) / 9007199254740992)
end

fn shuffle(items) then
  var result = copy_list(items)
  var n = len_of(items)
  while n > 1 then
    var idx = randint(n)
    n = n - 1
    var tmp = result[n]
    result[n] = result[idx]
    result[idx] = tmp
  end
  return result
end
