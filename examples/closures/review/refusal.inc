import "std/memory" { AllocError, AllocatedAction, Arena, Box, ReservationSource, Resettable }

fn test() -> Result[i32, AllocError] {
    var a: [512]u8 = 0
    var boxes = Arena.new(a)
    var b: [512]u8 = 0
    var actions = Arena.new(b)
    var source = ReservationSource.capture(actions)
    let n = Box[i32].new(22) with (allocator = boxes)?
    let f = fn(x: i32) { x + n.value() }
    var item = AllocatedAction.try_keep(source, f) catch failure {
        let (cause, original) = failure
        actions.reset()
        return Result.Ok(original(20))
    }
    Result.Ok(item.call(20))
}
fn main() -> i32 { test() catch _ { -1 } }
