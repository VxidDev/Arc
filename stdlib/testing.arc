import "./assert.arc"

fn assert_raises(task, msg) then
  try
    task()
  catch err then
    return true
  end
  RuntimeError("FAIL: " + msg)
end

class TestSuite
  var passed = 0
  var failed = 0
  fn run(self, name, task) then
    try
      task()
      self.passed = self.passed + 1
    catch err then
      self.failed = self.failed + 1
      print("FAIL", name, err)
    end
  end
  fn finish(self) then
    print("passed", self.passed, "failed", self.failed)
    assert_true(self.failed == 0, "Test suite failed")
  end
end
