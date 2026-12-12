#[derive(Clone, Copy)]
struct Particle { x: i64, y: i64, vx: i64, vy: i64 }
impl Particle {
    fn step(&mut self, size: i64) {
        self.x += self.vx;
        self.y += self.vy;
        if self.x < 0 || self.x >= size { self.vx = -self.vx; self.x += self.vx + self.vx; }
        if self.y < 0 || self.y >= size { self.vy = -self.vy; self.y += self.vy + self.vy; }
    }
}
fn main() {
    let n = 1_000_000i64;
    let size = 10_000i64;
    let mut ps: Vec<Particle> = Vec::new();
    for i in 0..n {
        ps.push(Particle { x: (i * 7919) % size, y: (i * 104729) % size, vx: i % 7 - 3, vy: i % 5 - 2 });
    }
    for _ in 0..200 {
        for i in 0..ps.len() { ps[i].step(size); }
    }
    let mut sum = 0i64;
    for p in &ps { sum += p.x * 3 + p.y; }
    println!("{}", sum);
}
