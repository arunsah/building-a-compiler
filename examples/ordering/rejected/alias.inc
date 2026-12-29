fn change(value: &mut i32, temp: Option[&mut i32]) -> void {
    match temp { Option.Some(x) -> { x += value }, Option.None -> () }
}
fn main() -> i32 {
    var n = 21
    change(n, Option.Some(&mut n))
    n
}
