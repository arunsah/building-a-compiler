import "std/diff" { Graph }

fn main() -> i32 {
    var g = Graph[1].init()
    let root = g.input(0) catch _ { return -1 }
    var p = [2.0]
    let answer = g.value_and_grad(root, p, p) catch _ { return -2 }
    answer as i32
}
