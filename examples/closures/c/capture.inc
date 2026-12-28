unsafe extern "c" fn apply(step: abi "c" fn(i32) -> i32, x: i32) -> i32
fn add(offset: i32) -> i32 {
    unsafe { apply(abi "c" fn(x) { x + offset }, 40) }
}
fn main() -> i32 { add(2) }
