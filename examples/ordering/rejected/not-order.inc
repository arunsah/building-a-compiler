trait Order { fn compare(self: &Self, other: &Self) -> i32 }
@derive(Order)
struct Version { major: i32 }
fn main() -> i32 { 42 }
