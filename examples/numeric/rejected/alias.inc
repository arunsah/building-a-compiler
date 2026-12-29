import "std/numeric"

fn main() -> i32 {
    var a = [[1.0, 2.0], [3.0, 4.0]]
    numeric.matmul_into(a, a, a)
    0
}
