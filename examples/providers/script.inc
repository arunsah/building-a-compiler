import "std/memory" { PageAllocator, Allocator, Box, AllocError, ReleaseError, Layout, Traced, Inspect, Image }
import "std/testing" { assert_eq }
import "std/io" { Handle, ErrorKind }

// This driver runs only against the temporary scripted library in check.sh.
test "a reported release error disarms fallback" -> Result[void, AllocError] {
    var t = Traced[PageAllocator].new(PageAllocator.new())
    let block = t.reserve(Layout.new(1, 1)?)?
    assert_eq(block.release(), Result.Err(ReleaseError { status = -22 }))
    assert_eq(t.retired(), 1usize)
    assert_eq(t.stats().attempts, Option.Some(1usize))
    assert_eq(t.stats().confirmed, Option.Some(0usize))
    let event = t.event(1) ?? { return Result.Err(AllocError.Full) }
    assert_eq(event.id, 1usize)
    assert_eq(event.status, -22i64)
    Result.Ok(())
}

fn pair(pages: &mut PageAllocator) -> Result[i32, AllocError] {
    let a = Box[u8].new(19u8) with (allocator = pages)?
    let b = Box[i32].new(23) with (allocator = pages)?
    Result.Ok((a.value() as i32) + b.value())
}

fn leave(pages: &mut PageAllocator) -> Result[i32, AllocError] {
    let a = Box[u8].new(42u8) with (allocator = pages)?
    Result.Ok(a.value() as i32)
}

test "a rejected second request publishes no owner" {
    var pages = PageAllocator.new()
    assert_eq(pair(pages), Result.Err(AllocError.Full))
    assert_eq(pages.stats().failures, 1usize)
    assert_eq(pages.retired(), 1usize)
    assert_eq(pages.attempts(), 1usize)
    assert_eq(pages.confirmed(), 0usize)
    assert_eq(pages.stats().live, 0usize)
}

test "failed automatic release leaves the saved result intact" {
    var pages = PageAllocator.new()
    assert_eq(leave(pages), Result.Ok(42))
    assert_eq(pages.attempts(), 1usize)
    assert_eq(pages.confirmed(), 0usize)
    assert_eq(pages.last_error(), Option.Some(ReleaseError { status = -22 }))
}

test "resume with exactly the 22 unsent bytes" {
    let image = Image[24].new([
        52, 43, 50, 0, 1, 0, 0, 0, 42, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    ])
    let first = image.dump(Handle.STDERR)
    assert_eq(first.is_err(), true)
    let e = first.err() ?? { return () }
    assert_eq(e.kind, ErrorKind.WouldBlock)
    assert_eq(e.transferred, 2usize)
    assert_eq(image.dump(Handle.STDOUT, start = e.transferred), Result.Ok(()))
}

fn main() -> i32 {
    var pages = PageAllocator.new()
    let result = leave(pages) catch _ { return 1 }
    if pages.attempts() != 1 or pages.confirmed() != 0 { return 2 }
    result
}
