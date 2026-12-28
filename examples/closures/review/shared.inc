fn main() -> i32 {
    var limit = 18
    let saved = &limit
    let passes = fn(n: i32) { n > saved }
    limit = 19
    if passes(19) { 42 } else { 23 }
}
