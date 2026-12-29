fn main() -> i32 {
    var a = [[1, 2], [3, 4]]
    var saved: Option[&mut [?]i32] = Option.None
    for (i, line) in &mut a.lines(axis = 0).enumerate() {
        if i == 0 { saved = Option.Some(&mut line) }
    }
    match saved {
        Option.Some(z) -> { z[0] = 42 },
        Option.None -> (),
    }
    a[0, 1]
}
