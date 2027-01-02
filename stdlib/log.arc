import "./time.arc"

var LOG_DEBUG = 0
var LOG_INFO = 1
var LOG_WARN = 2
var LOG_ERROR = 3

class Logger
  var level = LOG_INFO
  fn log(self, level, message) then
    if level >= self.level then
      var labels = ["DEBUG", "INFO", "WARN", "ERROR"]
      print(now(), labels[level], message)
    end
  end
end
