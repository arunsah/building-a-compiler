// Append this fixture to an isolated copy of std/fs with the two
// indicated call sites redirected. Exercise actual file operations.
fn fail_second_sync(fd: i32) -> i64 {
    let stat = unsafe { os.fstat(fd) } catch _ { return -5 }
    if describe(stat).kind == FileType.Directory { return -5 }
    unsafe { os.sync(fd) }
}

fn fail_write(file: &mut File, bytes: &[?]u8) -> Result[void, Error] {
    if bytes.len() == 2 {
        file.write_all(bytes[..1])?
        return Result.Err(Error { kind = ErrorKind.Os(5), transferred = 1 })
    }
    file.write_all(bytes)
}

fn main() -> i32 {
    var output = stage_replace("previous") catch _ { return 1 }
    if output.write_all("42".as_bytes()).is_ok() { return 2 }
    if output.write_all("7".as_bytes()).is_ok() { return 3 }
    let before = output.commit().err() ?? { return 4 }
    if before.publication() != Publication.Unpublished { return 5 }
    let after = replace_file("synced", "9".as_bytes(), durable = true).err() ?? { return 6 }
    if after.publication() != Publication.Published { return 7 }
    42
}
