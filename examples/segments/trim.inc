import "std/memory" { Arena, Traced, Allocator, Layout, SegmentedArena, ReleaseError }

// The check script changes only the release callback of a throw-away
// library copy. The child requests segments of 48, 56 and 72 bytes.
fn main() -> i32 {
    var bytes: [512]u8 = 0
    var provider = Traced[Arena].new(Arena.new(bytes))
    {
        var work = SegmentedArena.new(initial = 8, limit = 176) with (allocator = provider)
        for n in [8usize, 16usize, 32usize] {
            let layout = Layout.new(n, 1) catch _ { return 1 }
            let b = work.reserve(layout) catch _ { return 2 }
        }
        if work.trim() != Result.Err(ReleaseError { status = -22 }) { return 3 }
        if work.segments() != 0 or work.backing() != 0 or provider.retired() != 3 { return 4 }
        let event = provider.event(3 + POSITION) ?? { return 5 }
        if event.status != -22 { return 6 }
        work.trim() catch _ { return 7 }
        if provider.retired() != 3 { return 8 }
    }
    if provider.retired() != 3 { return 9 }
    42
}
