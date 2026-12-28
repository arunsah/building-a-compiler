fn store[F: Storable](value: F) -> void { }
fn main() -> i32 {
    var n = 41
    let loan = &mut n
    let action = fn() { loan += 1; loan }
    store(action)
    42
}
