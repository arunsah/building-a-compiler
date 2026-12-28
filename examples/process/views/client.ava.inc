import "./relay.ava" { keep, apply }

fn main() -> i32 {
    let data: [3]u8 = [19, 0, 23]
    let a = apply(keep, &data[..].reversed())
    let b = keep(&data[..])
    (a[0] + b[0]) as i32
}
