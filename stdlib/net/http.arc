import "__extras_http"

class HttpResponse
  var status = 0
  var body = ""
  var headers = []
end

fn http(method, url, body) then
  var raw = http_request(method, url, body)
  var response = HttpResponse()
  response.status = raw[0]
  response.body = raw[1]
  response.headers = raw[2]
  return response
end

fn http_get(url) then return http("GET", url, null) end
fn http_post(url, body) then return http("POST", url, body) end
