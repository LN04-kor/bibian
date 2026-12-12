fn main() {
    let size = 1600i64;
    let max_iter = 200i64;
    let (mut inside, mut total) = (0i64, 0i64);
    for py in 0..size {
        let ci = py as f64 * 3.0 / size as f64 - 1.5;
        for px in 0..size {
            let cr = px as f64 * 3.0 / size as f64 - 2.0;
            let (mut zr, mut zi) = (0.0f64, 0.0f64);
            let mut k = 0;
            while k < max_iter && zr * zr + zi * zi <= 4.0 {
                let t = zr * zr - zi * zi + cr;
                zi = 2.0 * zr * zi + ci;
                zr = t;
                k += 1;
            }
            total += k;
            if k == max_iter { inside += 1; }
        }
    }
    println!("{} {}", inside, total);
}
