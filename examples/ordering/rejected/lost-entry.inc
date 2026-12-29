import "std/sort" { Workspace, sort, FixedScratch }
struct Unreliable { stack: FixedScratch[i32, 8], reads: usize = 0 }
impl Workspace[i32] for Unreliable {
    fn spare(self: &Self) -> usize { self.stack.spare() }
    fn stage(self: &mut Self, value: i32) -> void { self.stack.stage(value) }
    fn last(self: &Self) -> Option[&i32] {
        if self.reads == 1 { return Option.None }
        self.stack.last()
    }
    fn unstage(self: &mut Self) -> Option[i32] {
        self.reads += 1
        self.stack.unstage()
    }
}
fn main() -> i32 {
    var a = [1,3,5,7,9,11,13,15,0,2,4,6,8,10,12,14,16]
    var w = Unreliable { stack = FixedScratch[i32, 8].init() }
    sort(a, scratch = w)
    var sum = 0
    for x in a { sum += x }
    sum
}
