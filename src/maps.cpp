#include "maps.h"
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace ki {
namespace {
constexpr int headerSize = 16, prgSize = 131072, chrSize = 65536;
constexpr int romSize = headerSize + prgSize + chrSize;
constexpr uint32_t fullRomCrc32 = 0xCCC47A57u;

uint32_t crc32(const std::vector<uint8_t>& bytes) {
    uint32_t crc = 0xffffffffu;
    for (uint8_t byte : bytes) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
    }
    return crc ^ 0xffffffffu;
}
[[noreturn]] void fail(const std::string& message) {
    throw std::runtime_error("Quest of Ki ROM: " + message);
}
}

uint8_t FloorMap::tileAtCell(int col, int row) const {
    // Conservative exterior collision, not a claim about unused ROM memory.
    if (col < 0 || row < 0 || col >= widthTiles() || row >= heightTiles())
        return 0;
    return tiles.at(static_cast<size_t>(row) * widthTiles() + col);
}
uint8_t FloorMap::tileAt(int x, int y) const {
    if (x < 0 || y < 0 || x >= widthPx || y >= heightPx) return 0;
    return tileAtCell(x/8, y/8);
}
bool FloorMap::solidAt(int x, int y) const { return tileAt(x,y) < 0x20; }
bool FloorMap::lethalFloorAt(int x, int y) const {
    return (tileAt(x,y) & 0xF1u) == 0x30u;
}
bool FloorMap::lethalCeilingAt(int x, int y) const {
    return (tileAt(x,y) & 0xF1u) == 0x31u;
}

RomData RomData::load(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) fail("cannot open file");
    if (stream.tellg() != romSize) fail("unsupported file size");
    stream.seekg(0);
    std::vector<uint8_t> bytes(romSize);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), romSize)) fail("cannot read file");
    return fromBytes(std::move(bytes));
}
RomData RomData::fromBytes(std::vector<uint8_t> bytes) {
    if(bytes.size()!=romSize) fail("unsupported file size");
    RomData rom;rom.bytes_=std::move(bytes);
    const auto& b = rom.bytes_;
    if (b[0]!='N' || b[1]!='E' || b[2]!='S' || b[3]!=0x1A ||
        b[4]!=8 || b[5]!=8 || b[6]!=0x41 || b[7]!=0)
        fail("unsupported iNES layout");
    if (crc32(b) != fullRomCrc32) fail("unsupported ROM revision/checksum");
    return rom;
}

uint8_t RomData::prgByte(int bank, int offset) const {
    if (bank < 0 || bank >= 16 || offset < 0 || offset >= 8192)
        fail("PRG read outside bank");
    return bytes_.at(headerSize + bank*8192 + offset);
}
uint8_t RomData::chrByte(int bank, int offset) const {
    if (bank < 0 || bank >= 64 || offset < 0 || offset >= 1024)
        fail("CHR read outside bank");
    return bytes_.at(headerSize + prgSize + bank*1024 + offset);
}
uint8_t RomData::cpuByte(int bank, int address) const {
    if (address < 0x8000 || address > 0xBFFF)
        fail("unsupported data pointer");
    // Every ROM data pointer is within its selected mapping slot.
    return prgByte(bank, address & 0x1fff);
}
int RomData::be16(int bank, int addr) const {
    return (int(cpuByte(bank,addr)) << 8) | cpuByte(bank,addr+1);
}
int RomData::le16(int bank, int addr) const {
    return cpuByte(bank,addr) | (int(cpuByte(bank,addr+1)) << 8);
}

FloorMap RomData::floor(int oneBased) const {
    if (oneBased < 1 || oneBased > 100) fail("floor must be between 1 and 100");
    const int index = oneBased - 1;
    // B000 bank 8: descriptor address table B0C3, pointers little endian.
    const int descriptor = le16(8, 0xB0C3 + 2*index);
    if (descriptor < 0xA000 || descriptor+4 > 0xBFFF)
        fail("bad floor descriptor");
    FloorMap f;
    f.floorNumber = oneBased;
    f.dataBank = cpuByte(8, descriptor);
    f.mapAddress = be16(8, descriptor+1);
    f.headerAddress = be16(8, descriptor+3);
    const int p = f.headerAddress;
    const int b = f.dataBank;
    if (b < 0 || b >= 16 || f.mapAddress < 0x8000 || p < 0x8000)
        fail("bad map/header address");
    f.worldYMax = be16(b, p);
    f.heightPx = f.worldYMax + 8;
    if (f.heightPx < 256 || f.heightPx > 672 || f.heightPx % 32 != 0)
        fail("bad map height");
    f.spawnX = be16(b,p+2)-8;
    f.spawnY = be16(b,p+4)-16;
    if (f.spawnX < 0 || f.spawnX >= f.widthPx ||
        f.spawnY < 0 || f.spawnY >= f.heightPx)
        fail("bad spawn");
    f.chrBanks = {cpuByte(b,p+6),cpuByte(b,p+7),cpuByte(b,p+8)};
    for (uint8_t chr : f.chrBanks)
        if (chr >= 64) fail("bad CHR bank");

    // $9C80 is the original raw starting time (DDB9); $9D00 wind (DDC5).
    f.timeLimit = cpuByte(0,0x9C80+index);
    const int windRaw = cpuByte(0,0x9D00+index);
    if (windRaw != 0 && windRaw != 1 && windRaw != 255) fail("bad wind value");
    f.wind = windRaw == 255 ? -1 : windRaw;

    // E251: one byte per 32x32 metatile, expanded via bank 0, $8000+id*16.
    // Map allocations never exceed the 8KiB bank in this revision.
    f.tiles.resize(static_cast<size_t>(f.widthTiles())*f.heightTiles());
    if ((f.mapAddress & 0x1fff) + 32 * (f.heightPx/32) > 8192)
        fail("map crosses PRG bank");
    for (int row=0; row<f.heightTiles(); ++row) {
        for (int col=0; col<f.widthTiles(); ++col) {
            const int id = cpuByte(b,f.mapAddress+32*(row/4)+col/4);
            const int subtile = 4*(row%4)+col%4;
            f.tiles[size_t(row)*f.widthTiles()+col] = cpuByte(0,0x8000+16*id+subtile);
        }
    }

    // DCC5: $FF terminator; type, optional chest code, Xlo,Xhi,Ylo,Yhi.
    int cursor = p+10;
    const int bankEnd = (p & ~0x1fff) + 8192;
    for (int slot=0x0A; slot<64; ++slot) {
        if (cursor >= bankEnd) fail("missing entity terminator");
        int type = cpuByte(b,cursor++);
        if (type == 255) return f;
        if (type < 5 || type > 0x52) fail("unexpected initial entity type");
        int recordRest = type==0x0D ? 5 : 4;
        if (cursor + recordRest > bankEnd) fail("incomplete entity");
        EntitySpawn e;
        e.slot = slot;
        e.type = type;
        if (type == 0x0D) {
            e.coffer = cpuByte(b,cursor++);
            if (e.coffer > 15) fail("bad chest code");
        }
        e.x = le16(b,cursor); cursor += 2;
        e.y = le16(b,cursor); cursor += 2;
        if (e.x < 0 || e.x >= f.widthPx || e.y < 0 || e.y >= f.heightPx)
            fail("bad entity coordinate");
        f.entities.push_back(e);
    }
    fail("entity list exceeds 54 initial slots");
}
} // namespace ki

