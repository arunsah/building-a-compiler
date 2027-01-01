import "std/math" { expr, Center, Scale, Multiply, Shift }
fn main() -> i32 {
    var data = [3.0,5.0,7.0]
    let plan = (expr(data) - 1.0) / 2.0 * 2.0 + 1.0
    data[0] = 9.0
    plan.sum() as i32
}
