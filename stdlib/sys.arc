import "__sys"
import "@stdlib/clib/platform.arc"
import "./list.arc"

fn get_args() then return copy_list(argv) end
