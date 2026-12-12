fn main() {
    let text = std::fs::read("input.txt").expect("read input.txt");
    let (mut lines, mut words, mut longest, mut cur) = (0i64, 0i64, 0i64, 0i64);
    for &c in &text {
        if c == b' ' || c == b'\n' || c == b'\t' || c == b'\r' {
            if c == b'\n' { lines += 1; }
            if cur > 0 { words += 1; longest = longest.max(cur); cur = 0; }
        } else {
            cur += 1;
        }
    }
    if cur > 0 { words += 1; longest = longest.max(cur); }
    println!("{} {} {}", lines, words, longest);
}
