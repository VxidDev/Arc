import "__time"

fn benchmark(task, runs) then
  if typeof(runs) != "int" or runs < 1 then RuntimeError("Expected positive run count.") end
  var i = 0
  var start = perf_counter()
  while i < runs then
    task()
    i = i + 1
  end
  return (perf_counter() - start) / runs
end
