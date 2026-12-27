#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace ki {

struct EntitySpawn {
    int type = 0;
    int x = 0;
    int y = 0;
    int coffer = -1; // extra byte immediately following type $0D only
    int slot = 0;   // first initial entity slot is $0A
};

struct FloorMap {
    int floorNumber = 0;
    int widthPx = 1024;
    int heightPx = 0;     // complete allocated tile grid
    int worldYMax = 0;    // original clamp, heightPx - 8
    int spawnX = 0;
    int spawnY = 0;
    int wind = 0;         // -1, 0, +1 (0.5 px/tick airborne)
    int timeLimit = 0;    // raw timer initialization ($9C80 table)
    int dataBank = 0;
    int mapAddress = 0;
    int headerAddress = 0;
    std::array<uint8_t, 3> chrBanks{};
    std::vector<uint8_t> tiles; // row-major raw 8x8 tile IDs
    std::vector<EntitySpawn> entities;

    int widthTiles() const { return widthPx / 8; }
    int heightTiles() const { return heightPx / 8; }
    uint8_t tileAtCell(int col, int row) const;
    uint8_t tileAt(int worldX, int worldY) const;
    bool solidAt(int worldX, int worldY) const;
    bool lethalFloorAt(int worldX, int worldY) const;
    bool lethalCeilingAt(int worldX, int worldY) const;
};

class RomData {
public:
    // Exact supported Japanese iNES image, checked before parsing.
    static RomData load(const std::filesystem::path& path);
    static RomData fromBytes(std::vector<uint8_t> bytes);
    FloorMap floor(int oneBased) const;
    uint8_t chrByte(int bank1KiB, int offset) const;
    uint8_t prgByte(int bank8KiB, int offset) const;

private:
    std::vector<uint8_t> bytes_;
    uint8_t cpuByte(int bank8KiB, int address) const;
    int be16(int bank, int address) const;
    int le16(int bank, int address) const;
};

} // namespace ki

