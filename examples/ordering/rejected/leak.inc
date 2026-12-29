fn leaked() -> Option[&i32] {
    let local = 42
    Option.Some(&local)
}
fn main() -> i32 { 0 }
