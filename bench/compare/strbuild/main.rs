use std::fmt::Write;
fn main() {
    let mut s = String::new();
    for i in 0..20_000_000i64 {
        write!(s, "{}", i).unwrap();
        s.push(',');
    }
    let mut sum: i64 = 0;
    for b in s.bytes() {
        sum += b as i64;
    }
    println!("{} {}", s.len(), sum);
}
