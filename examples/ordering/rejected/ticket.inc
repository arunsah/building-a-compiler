@move_only
struct Ticket { value: i32 }
fn consume(ticket: Ticket = Ticket { value = 21 }) -> i32 { ticket.value }
fn main() -> i32 { consume() + consume() }
