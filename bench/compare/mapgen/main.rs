const WIDTH: i64 = 61; const HEIGHT: i64 = 31; const ENEMY_COUNT: i64 = 8;
#[derive(Clone, Copy, PartialEq)] enum Tile { Floor, Wall, Stairs, Potion }
struct Enemy { x: i64, y: i64, hp: i64 }
struct Random { state: i64 }
impl Random { fn next(&mut self, limit: i64) -> i64 { self.state = (self.state * 48271) % 2147483647; self.state % limit } }
struct Dungeon { tiles: Vec<Tile>, enemies: Vec<Enemy>, rng: Random, player_x: i64, player_y: i64, depth: i64 }
impl Dungeon {
    fn walkable(&self, x: i64, y: i64) -> bool { x >= 1 && y >= 1 && x < WIDTH - 1 && y < HEIGHT - 1 && self.tiles[(y * WIDTH + x) as usize] != Tile::Wall }
    fn enemy_at(&self, x: i64, y: i64) -> Option<usize> { self.enemies.iter().position(|e| e.hp > 0 && e.x == x && e.y == y) }
    fn new_floor(&mut self) {
        self.tiles = Vec::new(); self.enemies = Vec::new(); self.player_x = 1; self.player_y = 1; self.depth += 1;
        for y in 0..HEIGHT { for x in 0..WIDTH {
            let border = x == 0 || y == 0 || x == WIDTH - 1 || y == HEIGHT - 1;
            let wall = border || (x % 2 == 0 && y % 2 == 0 && self.rng.next(4) != 0);
            self.tiles.push(if wall { Tile::Wall } else { Tile::Floor });
        } }
        self.tiles[((HEIGHT - 2) * WIDTH + WIDTH - 2) as usize] = Tile::Stairs;
        for i in 0..ENEMY_COUNT + 2 {
            let mut cell = self.rng.next(WIDTH * HEIGHT);
            loop {
                let (x, y) = (cell % WIDTH, cell / WIDTH);
                if self.walkable(x, y) && x + y >= 6 && self.tiles[cell as usize] == Tile::Floor && self.enemy_at(x, y).is_none() {
                    if i < ENEMY_COUNT { self.enemies.push(Enemy { x, y, hp: 3 + self.depth }); } else { self.tiles[cell as usize] = Tile::Potion; }
                    break;
                }
                cell = (cell + 1) % (WIDTH * HEIGHT);
            }
        }
    }
}
fn main() {
    let mut d = Dungeon { tiles: vec![], enemies: vec![], rng: Random { state: 12345 }, player_x: 1, player_y: 1, depth: 0 };
    let mut check: i64 = 0;
    for k in 0..200000i64 {
        d.new_floor();
        check = (check + d.enemies[(k % ENEMY_COUNT) as usize].x * 7 + d.enemies[0].y + d.tiles[(k % (WIDTH * HEIGHT)) as usize] as i64) % 1000000007;
    }
    println!("{}", check);
}
