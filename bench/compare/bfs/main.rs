fn next(s: &mut u64) -> u64 {
    *s ^= *s << 13;
    *s ^= *s >> 7;
    *s ^= *s << 17;
    *s
}
fn visit(dist: &mut [i64], queue: &mut Vec<usize>, wall: &[bool], to: usize, d: i64) {
    if !wall[to] && dist[to] < 0 {
        dist[to] = d;
        queue.push(to);
    }
}
fn main() {
    let (w, h) = (3000usize, 3000usize);
    let mut seed: u64 = 88172645463325252;
    let mut wall: Vec<bool> = Vec::new();
    for _ in 0..w * h {
        wall.push(next(&mut seed) % 100 < 30);
    }
    wall[0] = false;
    let mut dist = vec![-1i64; w * h];
    let mut queue: Vec<usize> = vec![0];
    dist[0] = 0;
    let mut head = 0;
    while head < queue.len() {
        let c = queue[head];
        head += 1;
        let (x, y) = (c % w, c / w);
        let d = dist[c] + 1;
        if x > 0 { visit(&mut dist, &mut queue, &wall, c - 1, d); }
        if x < w - 1 { visit(&mut dist, &mut queue, &wall, c + 1, d); }
        if y > 0 { visit(&mut dist, &mut queue, &wall, c - w, d); }
        if y < h - 1 { visit(&mut dist, &mut queue, &wall, c + w, d); }
    }
    let (mut sum, mut far) = (0i64, 0i64);
    for &v in &dist {
        if v > 0 { sum += v; far = far.max(v); }
    }
    println!("{} {} {}", queue.len(), far, sum);
}
