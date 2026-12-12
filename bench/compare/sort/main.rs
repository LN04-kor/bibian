fn next(s: &mut u64) -> u64 {
    *s ^= *s << 13;
    *s ^= *s >> 7;
    *s ^= *s << 17;
    *s
}
fn main() {
    let mut seed: u64 = 88172645463325252;
    let n = 5_000_000usize;
    let mut xs: Vec<i64> = Vec::new();
    for _ in 0..n {
        xs.push((next(&mut seed) % 1_000_000_000) as i64);
    }
    xs.sort_unstable();
    let mut check: i64 = 0;
    for i in (0..n).step_by(1000) {
        check = (check + xs[i]) % 1_000_000_007;
    }
    println!("{} {} {}", xs[0], xs[n - 1], check);
}
