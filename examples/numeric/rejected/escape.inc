import "std/numeric"
fn bad() -> Result[numeric.Rows[i32], numeric.Error] {
    let local = [1, 2, 3, 4]
    numeric.reshape(local, [2, 2])
}
fn main() -> i32 {
    let r = bad() catch _ { return -1 }
    let a = r.row(1)
    a[0]
}
