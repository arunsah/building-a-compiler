fn main() -> i32 {
    let data = [[1, 2], [3, 4]]
    for line in data.lines(axis = 2) { return line[0] }
    42
}
