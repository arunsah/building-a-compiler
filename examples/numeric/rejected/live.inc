import "std/numeric"

fn main() -> i32 {
    var a = [[1, 2, 40], [2, 3, 4]]
    let rows = numeric.reshape(&a.flat(), [3, 2]) catch _ { return -1 }
    let middle = rows.row(1)
    a[0, 2] = 0
    middle[0] + middle[1]
}
