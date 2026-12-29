import "std/order" { Order, Ordering }

@derive(Equal)
struct Version { major: i32, minor: i32 }

impl Order for Version {
    fn compare(self: &Self, other: &Self) -> Ordering {
        let major = self.major.compare(other.major)
        if major != Ordering.Equal { return major }
        self.minor.compare(other.minor)
    }
}

trait Earlier {
    @operator("<")
    fn earlier(self, other: Self) -> bool
}

impl Earlier for Version {
    fn earlier(self, other: Self) -> bool {
        self.compare(other) == Ordering.Greater
    }
}

fn main() -> i32 {
    let a = Version { major = 1, minor = 9 }
    let b = Version { major = 2, minor = 0 }
    if a < b { 42 } else { 0 }
}
