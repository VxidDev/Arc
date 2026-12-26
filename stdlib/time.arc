import "__time"
import "@stdlib/clib/platform.arc"

fn now() then return format_time("%Y-%m-%dT%H:%M:%S", timestamp()) end
