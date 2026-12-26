import "__time"
import "__platform"

fn now() then return format_time("%Y-%m-%dT%H:%M:%S", timestamp()) end
