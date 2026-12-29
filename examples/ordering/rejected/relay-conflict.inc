fn relay(slot: Option[&mut i32]) -> Option[&mut i32] { slot }
fn add(slot: Option[&mut i32]) -> void {
    match slot { Option.Some(x) -> { x += 1 }, Option.None -> () }
}
fn main() -> i32 {
    var n = 41
    let loan = relay(Option.Some(&mut n))
    n += 1
    add(loan)
    n
}
