// A missing place terminates the operation before evaluating the divisor.
import "std/collections" { ArrayList }
import "std/memory" { Arena }

fn main() -> i32 {
    var bytes: [64]u8 = 0
    var a = Arena.new(bytes)
    var list = ArrayList[i32].with_capacity(8) with (allocator = a) catch _ { return -1 }
    for n in 0i32..4i32 { list.append(n) catch _ { return -2 } }
    list[4] += 1 / 0
    42
}
