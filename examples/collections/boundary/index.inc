
pub fn index(first: &[?]u8, second: &[?]u8) -> Result[HashMap[i32, ArrayList[usize]], InsertError]
    with (tables: &mut Arena, offsets: &mut Arena)
{
    var entries = ArrayList[Entry].init() with (allocator = tables)
    feed(entries, first, 0)?
    feed(entries, second, first.len())?
    let prepared = prepare(entries)
    var positions = prepared?
    for e in entries {
        let n = digit(e) ?? { continue }
        positions[n].append(e.offset)?
    }
    Result.Ok(positions)
}
