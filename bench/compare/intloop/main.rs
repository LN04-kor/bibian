fn main() {
    let mut acc: i64 = 1;
    for i in 0..200_000_000i64 {
        acc = (acc * 31 + i) % 1_000_000_007;
    }
    println!("{}", acc);
}
