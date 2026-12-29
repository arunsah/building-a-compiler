fn add(slot: Option[&mut i32]) -> void {
    match slot { Option.Some(x) -> { x += 1 }, Option.None -> () }
}
fn main() -> i32 {
    var count = 40
    let saved: Option[&mut i32] = Option.Some(&mut count)
    add(saved)
    add(saved)
    count
}
