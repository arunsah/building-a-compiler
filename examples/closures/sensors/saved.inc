import "./alias.ava" { detector }
struct Saved[F] { test: F }
fn main() -> i32 {
    var saved = Saved { test = detector(9) }
    if saved.test(10) and not saved.test(12) { 42 } else { 0 }
}
