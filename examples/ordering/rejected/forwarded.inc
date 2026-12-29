fn current() -> Option[&mut i32] with (log: Option[&mut i32]) { log }

fn add(slot: Option[&mut i32]) -> void {
    match slot { Option.Some(v) -> { v += 1 }, Option.None -> () }
}

fn forward() -> void with (log: &mut i32) {
    let loan = current()
    log = 10
    add(loan)
}

fn main() -> i32 {
    var n = 41
    forward() with (log = n)
    n
}
