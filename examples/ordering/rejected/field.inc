struct Record { reading: Option[&i32] }

fn first(x: &i32) -> Option[&i32] { Option.Some(&x) }
fn value(p: Option[&i32]) -> i32 {
    match p { Option.Some(x) -> x, Option.None -> 0 }
}
fn main() -> i32 {
    let n = 21
    let a: Option[&i32] = Option.Some(&n)
    let r = Record { reading = n }
    value(a) + value(first(n))
}
