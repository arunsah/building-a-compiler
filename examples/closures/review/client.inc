import "./original.ava" { first, second }
fn main() -> i32 {
    let one = first(1)
    let two = second(2)
    one(19) + two(20)
}
