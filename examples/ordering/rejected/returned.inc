fn relay(slot: Option[&mut i32] = Option.None) -> Option[&mut i32] { slot }
fn add(slot: Option[&mut i32] = Option.None) -> void {
    match slot { Option.Some(x) -> { x += 1 }, Option.None -> () }
}
fn main() -> i32 {
    var n = 41
    let loan = relay(n)
    n += 1
    add(loan)
    n
}
