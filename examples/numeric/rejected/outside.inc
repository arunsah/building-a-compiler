import "std/numeric"

fn main() -> i32 {
    let x = [1, 2, 3, 4]
    let rows = numeric.reshape(x, [2, 2]) catch _ { return -1 }
    let outside = rows.row(2)
    outside[0]
}
