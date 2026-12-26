fn main() -> i32 {
    let text: [7]u8 = [49, 57, 32, 43, 32, 50, 51]
    var direct = Traced[PageAllocator].new(PageAllocator.new())
    let original = once(text, direct) catch _ { return 1 }
    if original != 42 or direct.count() != 4 or direct.live() != 0 { return 2 }
    if direct.stats().confirmed != Option.Some(2usize) { return 3 }
    let first = direct.event(2) ?? { return 4 }
    let last = direct.event(3) ?? { return 5 }
    if first.kind != EventKind.Retired or first.id != 2 or first.status != 0 { return 6 }
    if last.kind != EventKind.Retired or last.id != 1 or last.status != 0 { return 7 }
    var pages = PageAllocator.new()
    let answer = shared(text, pages) catch _ { return 8 }
    if answer != original or pages.confirmed() != 1 { return 9 }
    var a = Storage {}
    var local = Traced[Arena].new(Arena.new(a.bytes[..48]))
    var backup = Traced[PageAllocator].new(PageAllocator.new(), limit = 3)
    let again = retry(text, local, backup) catch _ { return 10 }
    if again != answer or local.retired() != 1 or backup.retired() != 2 { return 11 }
    if backup.stats().confirmed != Option.Some(2usize) or backup.missed() != 1 { return 12 }
    answer
}
