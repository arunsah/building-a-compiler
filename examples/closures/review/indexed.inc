struct Scale { n: i32 }
impl Scale {
    @call fn times(self: &Self, x: i32) -> i32 { self.n * x }
}
fn main() -> i32 {
    let scale = Scale { n = 2 }
    let p = [21, 5]
    scale(p[0])
}
