import "std/sort" { gather_into }
fn main() -> i32 {
    var src = [1, 2]
    let ids = [1usize, 0usize]
    if gather_into(src, ids, src).is_err() { return 1 }
    42
}
