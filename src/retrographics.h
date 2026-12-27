#pragma once
#include "maps.h"
#include <array>
#include <cstdint>
#include <vector>

namespace ki {
using NesPalette = std::array<uint8_t,32>;
struct StaticScreen {
    std::array<uint8_t,1024> nametable{}; // 960 tile IDs, 64 attribute bytes
    int backgroundBank = 0; // first 1KiB bank of reg0 pair
    int backgroundBank2 = -1; // reg1 pair; -1 means contiguous
    int paletteIndex = 0;
};
struct SpritePiece {
    int dx = 0, dy = 0;
    uint8_t tile = 0, attributes = 0;
};
struct PresentationFrame {
    StaticScreen screen;
    std::vector<SpritePiece> sprites; // absolute screen coordinates
    std::array<uint8_t,4> spriteBanks{0,0,0,0x1E};
    bool present = true;
    bool complete = false;
    int messagePointer=0, destination=0;
};
struct SpritePose {
    std::vector<SpritePiece> pieces;
    // Mapper register 5; floor sprites use 0x1E unless player pose chooses another.
    uint8_t playerChrBank = 0x1E;
};

class RetroGraphics {
public:
    // Runtime decoding from user's validated RomData; caller owns its lifetime.
    explicit RetroGraphics(const RomData& rom) : rom_(rom) {}
    NesPalette palette(int paletteIndex = 2) const;
    // RGB is a representative digital NTSC palette, not exact analog output.
    static uint32_t argb(uint8_t nesColor);
    uint8_t patternPixel(int bank1KiB, int tileWithinBank, int x, int y) const;
    uint8_t backgroundIndex(const FloorMap& f, const NesPalette& p, int worldX, int worldY) const;
    uint32_t backgroundPixel(const FloorMap& f, const NesPalette& p, int worldX, int worldY) const;
    // Returns ARGB (zero alpha for transparent sprite pixels).
    uint32_t spritePixel(const FloorMap& f, const NesPalette& p, uint8_t tile,
                         uint8_t attr, int x, int y, uint8_t playerChrBank,
                         unsigned animatedTick = 0) const;
    StaticScreen titleScreen(bool menu=false,bool continueSelected=false) const;
    StaticScreen stageCard(int floor,int lives,unsigned compressedScore,int timeLimit=-1) const;
    uint32_t screenPixel(const StaticScreen& s,const NesPalette& p,int x,int y) const;
    PresentationFrame gameOverScreen(int floor,unsigned compressedScore=0) const;
    StaticScreen retryCard(int floor,int lives,int timeLimit=-1,unsigned compressedScore=0) const;
    StaticScreen floorClearCard(int floor,int remaining,unsigned compressedScore,bool finished=false,int initialRemaining=-1) const;
    StaticScreen endingCard(int page) const;
    StaticScreen campaignEndingCard(int page) const;
    int titleAttractPalette(int tick,int animationPhase=0) const;
    StaticScreen attractNotice(int tick) const;
    PresentationFrame attractStoryPage(int page,int revealTokens=-1) const;
    StaticScreen bootLogo() const;
    PresentationFrame openingCinematic(int tick,int animationPhase=0,int soundTicks=373) const;
    PresentationFrame campaignCinematic(int tick) const;
    PresentationFrame campaignDialogue(int page,int revealTokens=-1) const;
    PresentationFrame endingEpilogueAtTick(int tick) const;
    PresentationFrame endingEpilogue(bool banner=false,int pairPose=5,int playerX=132) const;
    PresentationFrame interludeScreen(int floor,bool warp=false,int revealTokens=-1) const;
    PresentationFrame interludeAnimated(int floor,bool warp,int revealTokens,int animationTick,uint8_t blinkSeed=0) const;
    SpritePose deathPose(int counter,bool timeout=false,int specialCause=0) const;
    uint32_t presentationPixel(const PresentationFrame&,const NesPalette&,int x,int y) const;
    int selectPlayerPose(int vxFP,int vyFP,int rawState,bool rotateFlag,uint8_t& walkAccumulator) const;
    SpritePose projectilePose(int attack,unsigned tick) const;
    SpritePose timerHud(int timer) const;
    std::vector<uint8_t> scoreHud(unsigned score) const;
    int fadePalette(unsigned counter) const;
    SpritePose playerPose(int poseIndex, uint8_t extraAttr = 0) const;
    // State, tick and direction are the caller's original-equivalent entity state,
    // not automatically simulated by this asset decoder. Empty = unimplemented pose.
    SpritePose entityPose(int type, unsigned tick = 0, int state = 0, int direction = 0, bool revealed = false) const;

private:
    const RomData& rom_;
    uint8_t bankByte(int bank,int addr) const;
    void applyQueue(StaticScreen&,int bank,int addr,int count) const;
    void addOam(PresentationFrame&,int bank,int addr,int count) const;
    static std::array<uint8_t,3> rightDigits(int n,uint8_t blank);
    uint8_t fixed(int addr) const;
    uint8_t actor(int addr) const;
    uint8_t bank0(int addr) const;
};
}
