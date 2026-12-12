#include <cstdint>
#include <cstdio>
#include <vector>
using Number = int64_t;
constexpr Number width = 61, height = 31, enemyCount = 8;
enum class Tile { floor, wall, stairs, potion };
struct Enemy { Number x, y, hp; };
struct Random { Number state; Number next(Number limit) { state = (state * 48271) % 2147483647; return state % limit; } };
struct Dungeon {
    std::vector<Tile> tiles; std::vector<Enemy> enemies; Random rng{12345};
    Number playerX = 1, playerY = 1, depth = 0;
    bool walkable(Number x, Number y) const { return x >= 1 && y >= 1 && x < width - 1 && y < height - 1 && tiles[y * width + x] != Tile::wall; }
    Number enemyAt(Number x, Number y) const {
        for (Number i = 0; i < (Number)enemies.size(); ++i) { const auto &e = enemies[i]; if (e.hp > 0 && e.x == x && e.y == y) return i; }
        return -1;
    }
    void newFloor() {
        tiles = {}; enemies = {}; playerX = 1; playerY = 1; depth++;
        for (Number y = 0; y < height; y++) for (Number x = 0; x < width; x++) {
            bool border = x == 0 || y == 0 || x == width - 1 || y == height - 1;
            bool wall = border || (x % 2 == 0 && y % 2 == 0 && rng.next(4) != 0);
            tiles.push_back(wall ? Tile::wall : Tile::floor);
        }
        tiles[(height - 2) * width + width - 2] = Tile::stairs;
        for (Number i = 0; i < enemyCount + 2; i++) {
            Number cell = rng.next(width * height);
            for (;;) {
                Number x = cell % width, y = cell / width;
                if (walkable(x, y) && x + y >= 6 && tiles[cell] == Tile::floor && enemyAt(x, y) < 0) {
                    if (i < enemyCount) enemies.push_back({x, y, 3 + depth}); else tiles[cell] = Tile::potion;
                    break;
                }
                cell = (cell + 1) % (width * height);
            }
        }
    }
};
int main() {
    Dungeon d; Number check = 0;
    for (Number k = 0; k < 200000; k++) {
        d.newFloor();
        check = (check + d.enemies[k % enemyCount].x * 7 + d.enemies[0].y + (Number)d.tiles[k % (width * height)]) % 1000000007;
    }
    std::printf("%lld\n", (long long)check);
}
