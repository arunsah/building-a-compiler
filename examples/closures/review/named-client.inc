import "./named.ava" { Offset }
fn main() -> i32 {
    let op = Offset { n = 1 }
    op(19) + op.invoke(21)
}
