fn main() -> i32 {
    let source: [7]u8 = [49, 57, 32, 43, 32, 50, 51]
    var direct = Traced[PageAllocator].new(PageAllocator.new(), limit = 3)
    let first = once(source, direct) catch _ { return 1 }
    if direct.retired() != 2 or direct.missed() != 1 { return 2 }
    if direct.stats().confirmed != Option.Some(2usize) { return 3 }
    var pages = PageAllocator.new()
    let second = shared(source, pages) catch _ { return 4 }
    if first != second or pages.confirmed() != 1 { return 5 }
    second
}
