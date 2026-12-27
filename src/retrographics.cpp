#include "retrographics.h"
#include <stdexcept>
#include <algorithm>
#include <cstdlib>
#include <utility>

namespace ki {
namespace {
// Representative 2C02 RGB values (software display approximation).
constexpr uint32_t rgb64[64] = {
 0x626262,0x001FB2,0x2404C8,0x5200B2,0x730076,0x800024,0x730B00,0x522800,
 0x244400,0x005700,0x005C00,0x005324,0x003C76,0x000000,0x000000,0x000000,
 0xABABAB,0x0D57FF,0x4B30FF,0x8A13FF,0xBC08D6,0xD21269,0xC72E00,0x9D5400,
 0x607B00,0x209800,0x00A300,0x009942,0x007DB4,0x000000,0x000000,0x000000,
 0xFFFFFF,0x53AEFF,0x9085FF,0xD365FF,0xFF57FF,0xFF5DCF,0xFF7757,0xFA9E00,
 0xBDC700,0x7AE700,0x43F611,0x26EF7E,0x2CD5F6,0x4E4E4E,0x000000,0x000000,
 0xFFFFFF,0xB6E1FF,0xCED1FF,0xE9C3FF,0xFFC0FF,0xFFC1EE,0xFFC8C5,0xFFD79A,
 0xE9E681,0xC9F286,0xAFF5A8,0xA2F3D0,0xA6EAFB,0xB8B8B8,0x000000,0x000000
};
}
uint8_t RetroGraphics::fixed(int addr) const {
    if (addr < 0xC000 || addr > 0xFFFF) throw std::out_of_range("fixed PRG");
    return rom_.prgByte(addr < 0xE000 ? 14 : 15, addr & 0x1FFF);
}
uint8_t RetroGraphics::actor(int addr) const {
    if (addr < 0xA000 || addr > 0xBFFF) throw std::out_of_range("actor PRG");
    return rom_.prgByte(13,addr & 0x1FFF);
}
uint8_t RetroGraphics::bank0(int addr) const {
    if (addr < 0x8000 || addr > 0x9FFF) throw std::out_of_range("data PRG");
    return rom_.prgByte(0,addr & 0x1FFF);
}
NesPalette RetroGraphics::palette(int index) const {
    // C5FB–C63D, table $9600 contains 37 valid pointers.
    if (index < 0 || index >= 37) throw std::out_of_range("palette index");
    int a = bank0(0x9600+2*index) | (int(bank0(0x9601+2*index))<<8);
    NesPalette p{};
    for(int i=0;i<32;++i) p[i]=bank0(a+i)&0x3f;
    // Background color aliases $3F10/14/18/1C; sprite color zero is transparent.
    return p;
}
uint32_t RetroGraphics::argb(uint8_t c) { return 0xFF000000u | rgb64[c&63]; }
uint8_t RetroGraphics::patternPixel(int bank,int tile,int x,int y) const {
    if(x<0||x>7||y<0||y>7||tile<0||tile>=64) throw std::out_of_range("pattern pixel");
    int offset=tile*16+y, shift=7-x;
    return uint8_t(((rom_.chrByte(bank,offset)>>shift)&1) |
        (((rom_.chrByte(bank,offset+8)>>shift)&1)<<1));
}
uint8_t RetroGraphics::backgroundIndex(const FloorMap& f,const NesPalette& p,int x,int y) const {
    if (x<0||y<0||x>=f.widthPx||y>=f.heightPx) return p[0];
    int tile=f.tileAt(x,y);
    int c=patternPixel(8+tile/64,tile%64,x&7,y&7);
    return p[c]; // cleared attributes, palette 0
}
uint32_t RetroGraphics::backgroundPixel(const FloorMap& f,const NesPalette& p,int x,int y) const {
    return argb(backgroundIndex(f,p,x,y));
}
uint32_t RetroGraphics::spritePixel(const FloorMap& f,const NesPalette& p,uint8_t tile,
        uint8_t attr,int x,int y,uint8_t playerBank,unsigned tick) const {
    if (x<0||x>7||y<0||y>15) return 0;
    if(attr&0x40) x=7-x;
    if(attr&0x80) y=15-y;
    int t=(tile&0xFE)+(y/8), bank;
    if(tile&1) {
        const int slot=t/64;
        if(slot==3) bank=playerBank;
        else {
            bank=f.chrBanks[slot];
            if(slot==2 && (bank&0xFE)==0x12)
                bank=0x12+((tick>>4)&1); // supply active tick when not frozen
        }
    } else bank=8+t/64;
    int c=patternPixel(bank,t%64,x,y&7);
    if(!c) return 0; 
    return argb(p[16+4*(attr&3)+c]);
}
StaticScreen RetroGraphics::titleScreen(bool menu,bool cont) const {
    StaticScreen s;
    s.backgroundBank=4;s.paletteIndex=4;
    for(int i=0;i<1024;++i)s.nametable[i]=bank0(0x9000+i);
    if(menu) {
        // D779 queue records: high/low PPU address, count, bytes.
        int i=0x9400;
        while(i<0x9449) {
            int a=(bank0(i)<<8)|bank0(i+1), n=bank0(i+2);i+=3;
            for(int j=0;j<n;++j) s.nametable.at((a-0x2000)+j)=bank0(i++);
        }
        s.nametable.at(0x248)=cont?0x40:0x2A;
        s.nametable.at(0x288)=cont?0x2A:0x40;
    }
    return s;
}
StaticScreen RetroGraphics::stageCard(int floor,int lives,unsigned compressedScore,int timeLimit) const {
    StaticScreen s;
    s.backgroundBank=0;s.paletteIndex=1;
    // Stable visible card clears nametable to tile zero after C577.
    auto queue=[&](int start,int count) {
        for(int i=start;i<start+count;) {
            int a=(fixed(i)<<8)|fixed(i+1), n=fixed(i+2);i+=3;
            if(i+n>start+count)throw std::runtime_error("stage card command");
            for(int j=0;j<n;++j)s.nametable.at((a-0x2000)+j)=fixed(i++);
        }
    };
    auto number=[&](int n) {
        n=std::min(255,std::max(0,n));
        std::array<uint8_t,3> digits{uint8_t(0x60+n/100),uint8_t(0x60+n/10%10),uint8_t(0x60+n%10)};
        int shift=0;
        for(int i=0;i<2&&digits[0]==0x60;++i){digits[0]=digits[1];digits[1]=digits[2];digits[2]=0x85;++shift;}
        return std::make_pair(digits,2-shift);
    };
    auto [floorDigits,fd]=number(floor);
    for(int i=0;i<5;++i)s.nametable.at(0x1AB+i)=fixed(0xD995+i);
    for(int i=0;i<3;++i)s.nametable.at(0x1B0+i)=floorDigits[i];
    for(int i=0;i<5;++i)s.nametable.at(0x1B1+fd+i)=fixed(0xD99B+i);
    queue(0xDA33,10);
    if(lives==1)queue(0xDA11,9);
    else if(lives==2)queue(0xDA2A,9);
    else {
        auto [lifeDigits,ld]=number(lives);
        for(int i=0;i<3;++i)s.nametable.at(0x292+i)=lifeDigits[i];
        for(int i=0;i<5;++i)s.nametable.at(0x293+ld+i)=fixed(0xD9FC+i);
    }
    queue(0xDAA1,11); // DA3D: time-limit heading and number
    auto [timeDigits,td]=number(timeLimit<0?rom_.floor(floor).timeLimit:timeLimit);
    for(int i=0;i<3;++i)s.nametable.at(0x231+i)=timeDigits[i];
    for(int i=0;i<6;++i)s.nametable.at(0x232+td+i)=fixed(0xDAAD+i);
    s.nametable.at(0x213+td)=0xF7;
    queue(0xD6F0,8); // first record only
    auto score=scoreHud(compressedScore);
    for(int i=0;i<9;++i)s.nametable.at(0x0AA+i)=score[i];
    return s;
}
uint32_t RetroGraphics::screenPixel(const StaticScreen& s,const NesPalette& p,int x,int y) const {
    if(x<0||y<0||x>=256||y>=240)return argb(p[0]);
    int col=x/8,row=y/8,t=s.nametable[row*32+col];
    int attr=s.nametable[960+(row/4)*8+col/4];
    int shift=2*((col/2)&1)+4*((row/2)&1);
    int bank=t<128?s.backgroundBank:(s.backgroundBank2<0?s.backgroundBank+2:s.backgroundBank2);
    int c=patternPixel(bank+(t/64)%2,t%64,x&7,y&7);
    return argb(p[c?4*((attr>>shift)&3)+c:0]);
}
uint8_t RetroGraphics::bankByte(int bank,int addr) const {
    if(addr<0x8000||addr>0xFFFF)throw std::out_of_range("presentation address");
    return rom_.prgByte(bank,addr&0x1FFF);
}
void RetroGraphics::applyQueue(StaticScreen& s,int bank,int addr,int count) const {
    int end=addr+count;
    while(addr<end) {
        int high=bankByte(bank,addr++),low=bankByte(bank,addr++),n=bankByte(bank,addr++);
        int dst=((high&0xF7)<<8)|low, step=(high&8)?32:1;
        if(addr+n>end)throw std::runtime_error("presentation queue size");
        for(int i=0;i<n;++i,dst+=step){
            if(dst<0x2000||dst>=0x2400)throw std::runtime_error("presentation queue address");
            s.nametable.at(dst-0x2000)=bankByte(bank,addr++);
        }
    }
}
void RetroGraphics::addOam(PresentationFrame& a,int bank,int addr,int count) const {
    for(int i=0;i<count;++i){
        int y=bankByte(bank,addr+4*i);
        if(y>=239)continue;
        a.sprites.push_back({bankByte(bank,addr+4*i+3),y+1,bankByte(bank,addr+4*i+1),bankByte(bank,addr+4*i+2)});
    }
}
std::array<uint8_t,3> RetroGraphics::rightDigits(int n,uint8_t blank) {
    n=std::min(999,std::max(0,n));
    return {n>=100?uint8_t(0x60+n/100):blank,n>=10?uint8_t(0x60+n/10%10):blank,uint8_t(0x60+n%10)};
}
uint32_t RetroGraphics::presentationPixel(const PresentationFrame& a,const NesPalette&p,int x,int y) const {
    auto v=screenPixel(a.screen,p,x,y);
    if(x<0||x>=256||y<0||y>=240)return v;
    const auto& s=a.screen;int t=s.nametable[(y/8)*32+x/8];
    int cb=t<128?s.backgroundBank:(s.backgroundBank2<0?s.backgroundBank+2:s.backgroundBank2);
    bool bgOpaque=patternPixel(cb+(t/64)%2,t%64,x&7,y&7)!=0;
    for(auto it=a.sprites.rbegin();it!=a.sprites.rend();++it){
        const auto& u=*it;
        int xx=x-u.dx,yy=y-u.dy;
        if(xx<0||xx>=8||yy<0||yy>=16)continue;
        if((u.attributes&0x20)&&bgOpaque)continue;
        if(u.attributes&0x40)xx=7-xx;
        if(u.attributes&0x80)yy=15-yy;
        int t2=(u.tile&0xFE)+yy/8, slot=t2/64;
        int bank=(u.tile&1)?a.spriteBanks[slot]:((slot<2?s.backgroundBank:(s.backgroundBank2<0?s.backgroundBank+2:s.backgroundBank2))+(slot&1));
        int c=patternPixel(bank,t2%64,xx,yy&7);
        if(c)v=argb(p[16+4*(u.attributes&3)+c]);
    }
    return v;
}

PresentationFrame RetroGraphics::gameOverScreen(int floor,unsigned compressedScore) const {
    if(floor<1||floor>100)throw std::out_of_range("game over floor");
    PresentationFrame a;
    a.screen.backgroundBank=0x22;a.screen.backgroundBank2=2;a.screen.paletteIndex=0x22;
    std::fill_n(a.screen.nametable.begin(),960,0x85);
    applyQueue(a.screen,8,0xBD30,0x32);
    applyQueue(a.screen,8,0xBD62,0x26);
    auto d=rightDigits(floor,0x85);
    for(int i=0;i<3;++i)a.screen.nametable.at(0x2A8+i)=d[i];
    applyQueue(a.screen,14,0xD6F0,8);
    auto score=scoreHud(compressedScore);
    for(int i=0;i<9;++i)a.screen.nametable.at(0x0AA+i)=score[i];
    addOam(a,8,0xBD8B,7);
    return a;
}
StaticScreen RetroGraphics::retryCard(int floor,int lives,int timeLimit,unsigned compressedScore) const {
    auto s=stageCard(floor,lives,compressedScore,timeLimit);
    // BD08 uses C5C2 with fill84; BAD2 also dispatches D6AB score.
    for(int i=0;i<960;++i) if(!s.nametable[i]) s.nametable[i]=0x84;


    return s;
}
StaticScreen RetroGraphics::floorClearCard(int floor,int remaining,unsigned compressedScore,bool finished,int initialRemaining) const {
    StaticScreen s;s.paletteIndex=1;
    std::fill_n(s.nametable.begin(),960,0x84);
    applyQueue(s,8,0xBA86,0x3A);
    auto heading=rightDigits(floor,0x85),time=rightDigits(initialRemaining<0?remaining:initialRemaining,0x85),bonus=rightDigits(remaining,0x84);
    for(int i=0;i<3;++i){s.nametable.at(0x1A8+i)=heading[i];s.nametable.at(0x230+i)=time[i];s.nametable.at(0x290+i)=bonus[i];}
    applyQueue(s,14,0xD6F0,8);
    auto score=scoreHud(compressedScore);
    for(int i=0;i<9;++i)s.nametable.at(0x0AA+i)=score[i];
    if(finished)s.nametable.at(0x292)=0x84;
    return s;
}
StaticScreen RetroGraphics::endingCard(int page) const {
    if(page<0||page>=4)throw std::out_of_range("ending card page");
    StaticScreen s;
    s.backgroundBank=bankByte(3,0xB4CF+2*page);s.backgroundBank2=bankByte(3,0xB4D0+2*page);
    s.paletteIndex=0x23;
    std::fill_n(s.nametable.begin(),960,0x84);
    int ptr=bankByte(3,0xB4EA+2*page)|(int(bankByte(3,0xB4EB+2*page))<<8);
    int cursor=0xB4D7;
    for(int i=0;i<page;++i){while(bankByte(3,cursor++)!=0xFF){}}
    for(int guard=0;guard<16;++guard){
        int n=bankByte(3,cursor++);
        if(n==0xFF)return s;
        applyQueue(s,3,ptr,n);ptr+=n;
    }
    throw std::runtime_error("ending page queue");
}
StaticScreen RetroGraphics::campaignEndingCard(int page) const {
    if(page<0||page>=14)throw std::out_of_range("campaign card page");
    StaticScreen s;s.backgroundBank=page==13?0x22:0x1A;s.backgroundBank2=2;s.paletteIndex=0x23;
    std::fill_n(s.nametable.begin(),960,0x84);
    int ptr=bankByte(3,0xAD81+2*page)|(int(bankByte(3,0xAD82+2*page))<<8);
    int cursor=0xAD43;
    for(int i=0;i<page;++i){while(bankByte(3,cursor++)!=0xFF){}}
    for(int guard=0;guard<16;++guard){
        int n=bankByte(3,cursor++);
        if(n==0xFF)return s;
        applyQueue(s,3,ptr,n);ptr+=n;
    }
    throw std::runtime_error("campaign card queue");
}
int RetroGraphics::titleAttractPalette(int tick,int animationPhase) const {
    // BADF, bank2: count advances on global frame low2==0.
    tick=std::max(0,tick);
    int count=(tick+(animationPhase&3))/4;
    if(count<255)return bankByte(2,0xBB49+std::min(143,count));
    return bankByte(2,0xBBD9+std::min(3,(tick-1020)/8<0?0:(tick-1020)/8));
}
StaticScreen RetroGraphics::attractNotice(int tick) const {
    // A008-A06A: two queues are on NT1; no sprites. Four 8-frame fade steps.
    StaticScreen s;s.backgroundBank=0;s.backgroundBank2=2;
    std::fill_n(s.nametable.begin(),960,0x84);
    const auto q=[&](int ptr,int end){
        while(ptr<end){
            int addr=(int(bankByte(2,ptr))<<8)|bankByte(2,ptr+1),n=bankByte(2,ptr+2);ptr+=3;
            if(addr<0x2400||addr+n>0x27C0||ptr+n>end)throw std::runtime_error("attract notice queue");
            for(int i=0;i<n;++i)s.nametable[addr-0x2400+i]=bankByte(2,ptr+i);
            ptr+=n;
        }
    };
    q(0xA296,0xA2C3);q(0xA2C3,0xA2F8);
    tick=std::max(0,tick);
    int counter=tick<32?tick:tick<287?31:std::max(0,31-(tick-287));
    s.paletteIndex=bankByte(2,0xA18F + ((counter>>3)&3));
    return s;
}
PresentationFrame RetroGraphics::attractStoryPage(int page,int revealTokens) const {
    // A008 bank2, ten illustrated messages and sprite tables.
    if(page<0||page>=10)throw std::out_of_range("attract page");
    PresentationFrame a;
    auto& s=a.screen;
    s.backgroundBank=bankByte(2,0xAE84+8*page);
    s.backgroundBank2=bankByte(2,0xAE85+8*page);
    s.paletteIndex=bankByte(2,0xAE7A+page);
    for(int i=0;i<4;++i)a.spriteBanks[i]=bankByte(2,0xAE86+8*page+i);
    std::fill_n(s.nametable.begin(),960,0x84);
    const auto ptrAt=[&](int ptr){return bankByte(2,ptr)|(int(bankByte(2,ptr+1))<<8);};
    int ptr=ptrAt(0xA2F8+2*page);
    for(int row=0;row<12;++row)for(int col=0;col<16;++col)
        s.nametable[0x88+32*row+col]=bankByte(2,ptr+16*row+col);
    ptr=ptrAt(0xAA8C + 2*page);
    for(int i=0;i<64&&bankByte(2,ptr+4*i)!=0xEF;++i)addOam(a,2,ptr+4*i,1);
    ptr=ptrAt(0xADC6+2*page);
    for(int i=0;i<32;++i)s.nametable[960+i]=bankByte(2,ptr+i);
    std::fill(s.nametable.begin()+992,s.nametable.end(),0xFF);
    ptr=ptrAt(0xAED4+2*page);a.messagePointer=ptr;
    int dst=0x264,line=0;
    for(int step=0;step<1024&&ptr<0xC000;++step){
        if(revealTokens>=0&&step>=revealTokens)break;
        uint8_t t=bankByte(2,ptr++);
        if(t==0x5F){a.complete=true;break;}
        if(t==0)continue;
        if(t==0x5E){dst=0x264+64*(++line);continue;}
        if(t==0xBF||t==0xF7){if(dst>=32&&dst<960)s.nametable[dst-32]=t;continue;}
        if(dst>=960)break;
        s.nametable[dst++]=t;
    }
    return a;
}

StaticScreen RetroGraphics::bootLogo() const {
    // BF02 first boot only. BP background pair 34/2; BF66 clears 960 tiles and 64 attrs.
    StaticScreen s;s.backgroundBank=0x22;s.backgroundBank2=2;s.paletteIndex=0x23;
    std::fill_n(s.nametable.begin(),960,0x84);
    std::fill(s.nametable.begin()+960,s.nametable.end(),0xFF);
    applyQueue(s,3,0xBFAA,0x1B);
    applyQueue(s,3,0xBFC5,0x1B);
    applyQueue(s,3,0xBFE0,0x1B);
    return s;
}
PresentationFrame RetroGraphics::openingCinematic(int tick,int animationPhase,int soundTicks) const {
    // C332 -> C723 -> BB00: actual startup story sequence (not floor60 A000).
    // BG setup BB00..BC1E uses columns, two queues, and 88 1x4 strips.
    tick=std::max(0,tick);
    PresentationFrame a;
    auto& s=a.screen;
    s.backgroundBank=0x20;s.backgroundBank2=0x22;s.paletteIndex=0x0D;
    a.spriteBanks={0x27,0x0D,9,10};
    for(int x=0;x<32;++x)for(int y=0;y<20;++y)
        s.nametable[32*y+x]=bankByte(3,0xBD7B+21*(x&3)+y);
    // Queue addresses with bit 3 of high byte set use vertical increment (BD51).
    applyQueue(s,3,0xBDCE,0x31);
    applyQueue(s,3,0xBDFF,0x23);
    for(int i=0;i<88;++i) {
        int strip=bankByte(3,0xBE62+i);
        for(int j=0;j<4;++j)s.nametable[640+4*i+j]=bankByte(3,0xBE22+4*strip+j);
    }
    for(int i=0;i<64;++i)s.nametable[960+i]=bankByte(3,0xBEC2+i);
    // BC40 sound5 start, BC45 waits one NMI, then fractional descent:
    // frac initially AF, add A0; subtract one Y only on carry-clear.
    // Each 8 ticks = 3 pixels; final threshold $4F at 256 ticks.
    if(tick>0&&tick<256) {
        int y=0xAF-tick+(0xAF+0xA0*tick)/256;
        int q=((tick+animationPhase)<<1)&0x30;
        for(int i=0;i<6;++i) {
            int dy=bankByte(3,0xBD21+i),dx=bankByte(3,0xBD29+i);
            a.sprites.push_back({0x79+dx,y+dy+1,bankByte(3,0xBCE1+q+2*i),
                                  bankByte(3,0xBCE2+q+2*i)});
        }
    } else if(tick>=256)addOam(a,3,0xBD31,8);
    // BCCE waits 100 frames; BCD8 waits at least one extra frame and SFX5 completion.
    a.complete=tick>=std::max(357,soundTicks);
    return a;
}

PresentationFrame RetroGraphics::campaignCinematic(int tick) const {
    // Original D62F auto-walk ends at $0198,$0110. Fixed visible world origin $0118,$0090.
    tick=std::max(0,tick);
    PresentationFrame a;
    auto& s=a.screen;
    s.backgroundBank=8;s.backgroundBank2=tick>=1223?0x24:0x0A;s.paletteIndex=15;
    a.spriteBanks={12,38,16,28};
    const auto f=rom_.floor(60);
    for(int y=0;y<30;++y)for(int x=0;x<32;++x)
        s.nametable[y*32+x]=f.tileAtCell(35+x,18+y);
    // A356/A65A update alternate nametable $2400, visible col3,row19.
    const auto queue=[&](int ptr,int end) {
        while(ptr<end) {
            const int address=(int(bankByte(3,ptr))<<8)|bankByte(3,ptr+1);
            const int n=bankByte(3,ptr+2);ptr+=3;
            if(ptr+n>end||address<0x2400||address+n>0x27C0)
                throw std::runtime_error("campaign cinematic queue");
            for(int k=0;k<n;++k) {
                int q=address+k-0x2400,x=(q%32)-3,y=(q/32-19+30)%30;
                if(x>=0&&x<32)s.nametable[y*32+x]=bankByte(3,ptr+k);
            }
            ptr+=n;
        }
    };
    if(tick>=1226)queue(0xA37C,0xA3B2);
    if(tick>=1227)queue(0xA3B2,0xA3EC);
    if(tick>=2625)queue(0xA680,0xA6B6);
    if(tick>=2626)queue(0xA6B6,0xA6F0);
    std::array<SpritePiece,4> player{};
    // A23A writes four 8x16 sprite IDs to fixed OAM 6..9.
    const auto setPose=[&](int offset,int bank) {
        a.spriteBanks[3]=static_cast<uint8_t>(bank);
        for(int i=0;i<4;++i)player[i]={128+8*(i&1),120+16*(i/2),bankByte(3,0xA24E + offset+i),0};
    };
    if(tick<8)setPose(0,0x1C);
    else if(tick<582)setPose(4,0x1E);
    else if(tick<590)setPose(0,0x1C);
    else if(tick<670)setPose(8,0x1D);
    else if(tick<918)setPose(12,0x1D);
    else if(tick<926)setPose(8,0x1D);
    else if(tick<1006)setPose(16,0x1D);
    else if(tick<1118)setPose(8,0x1D);
    else if(tick<1134)setPose(20,0x1D);
    else if(tick<1142)setPose(8,0x1D);
    else if(tick<1158)setPose(24,0x1D);
    else setPose(8,0x1D);
    if(tick>1294&&tick<=1422) {
        const int counter=std::min(127,tick-1295),idx=(counter>>2)&7;
        a.spriteBanks[3]=bankByte(3,0xA41B+2*idx);
        int walks=std::min(15,(tick-1294)/8);
        for(int i=0;i<4;++i)player[i]={128+8*(i&1)-walks,120+16*(i/2),
            bankByte(3,0xA42B+4*idx+i),bankByte(3,0xA41C+2*idx)};
    } else if(tick>1422) {
        int counter=std::min(63,tick-1423),idx=counter>>3;
        a.spriteBanks[3]=bankByte(3,0xA471+idx);
        for(int i=0;i<4;++i) {
            const int q=0xA47A+16*idx+4*i;
            player[i]={bankByte(3,q+3),int(bankByte(3,q))+1,
                       bankByte(3,q+1),bankByte(3,q+2)};
        }
    }
    if(tick>1486) {
        int counter=std::min(127,tick-1487);
        int offset=bankByte(3,0xA53E + counter);
        for(int i=0;i<4;++i)player[i].tile=bankByte(3,0xA536+offset+i);
        s.paletteIndex=offset?17:2;
    }
    for(int i=0;i<4;++i)if(player[i].dy<240&&(tick<1742||i>=2))a.sprites.push_back(player[i]);
    // F810 local actor $33: body and subsidiary OAM slots 10,12,13.
    // A285/A2D3/A33A manipulate world pos and visibility.
    if(tick<1102) {
        int x=380,y=272,attr=2;
        auto phase=[&](int base){return std::max(0,tick-base-1);};
        if(tick>654&&tick<=974) {
            int q=phase(tick<=782?654:tick<=910?782:910)&3;
            s.paletteIndex=bankByte(3,0xA27D+2*q);
            attr=bankByte(3,0xA27E + 2*q);
        }
        if(tick>782&&tick<=910) {
            int c=phase(782),d=c>>3;
            int sign=static_cast<int8_t>(bankByte(3,0xA336+(c&3)));
            x+=sign*d;
        } else if(tick>910&&tick<=974) {
            int c=phase(910),sign=static_cast<int8_t>(bankByte(3,0xA336+(c&3)));
            x+=sign*15;y+=sign*(c<<2);
        } else if(tick>974) {
            int c=phase(974);
            if((c<64?(c&1):(c&3))==0)y=784;
        }
        if(tick==782||tick==910||tick==974) {s.paletteIndex=tick==974?15:16;attr=tick==974?2:1;}
        if(y>=152&&y<392) {
            a.sprites.push_back({x-280,y-152,0x6D,static_cast<uint8_t>(attr)});
            if(y+16<392){
                a.sprites.push_back({x-284,y-136,0x69,3});
                a.sprites.push_back({x-276,y-136,0x6B,3});
            }
        }
    }
    if(tick>=1222&&tick<1230)s.paletteIndex=14;
    else if(tick>=1230&&tick<=1486)s.paletteIndex=2;
    if(tick>=1742&&tick<1748)s.paletteIndex=14;
    else if(tick>=1748)s.paletteIndex=17;
    // A5D1 portrait OAM and A647 hide. A1FC–A207 runs original flash sequence.
    bool portrait=tick>=1748&&tick<=2260;
    if(tick>2260&&tick<2516)portrait=(tick-2261)<128&&bankByte(3,0xA53E + tick-2261)==0;
    if(portrait)for(int i=0;i<20;++i)
        a.sprites.push_back({bankByte(3,0xA633+i),int(bankByte(3,0xA5F7+i))+1,
                            bankByte(3,0xA60B+i),bankByte(3,0xA61F+i)});
    if(tick>=2618&&tick<2625)s.paletteIndex=14;
    a.complete=tick>=3374;
    return a;
}

PresentationFrame RetroGraphics::campaignDialogue(int page,int revealTokens) const {
    if(page<0||page>=5)throw std::out_of_range("campaign dialogue page");
    PresentationFrame a;auto& s=a.screen;
    s.backgroundBank=0x18;s.backgroundBank2=2;s.paletteIndex=0x21;
    std::fill_n(s.nametable.begin(),960,0x84);
    std::fill_n(s.nametable.begin()+992,32,0xFF);
    for(int row=0;row<12;++row)for(int col=0;col<16;++col)
        s.nametable.at(0x88+32*row+col)=bankByte(3,0xA7D1+16*row+col);
    addOam(a,3,0xA8BD,6);
    int ptr=bankByte(3,0xA96D+2*page)|(int(bankByte(3,0xA96E + 2*page))<<8);
    a.messagePointer=ptr;
    int addr=0x2264,line=0;
    for(int step=0;step<1024&&ptr<0xC000;++step){
        if(revealTokens>=0&&step>=revealTokens)break;
        uint8_t t=bankByte(3,ptr++);
        if(t==0x5F){a.complete=true;break;}
        if(t==0)continue;
        if(t==0x5E){addr=0x2264+64*(++line);continue;}
        if(t==0xBF||t==0xF7){if(addr>=0x2020&&addr<0x23C0)s.nametable[addr-0x2020]=t;continue;}
        if(addr<0x2000||addr>=0x23C0)break;
        s.nametable[addr++-0x2000]=t;
    }
    return a;
}

PresentationFrame RetroGraphics::endingEpilogue(bool banner,int pairPose,int playerX) const {
    PresentationFrame a;
    a.screen.backgroundBank=8;a.screen.backgroundBank2=0x22;a.screen.paletteIndex=0x24;
    a.spriteBanks={0x1B,0,0x25,0x1E};
    for(int row=0;row<20;++row)for(int col=0;col<32;++col)
        a.screen.nametable[row*32+col]=bankByte(3,0xB752+row)|((col*2)&14);
    std::fill_n(a.screen.nametable.begin()+20*32,320,0xCF);
    std::fill_n(a.screen.nametable.begin()+1000,16,0xFF);
    if(banner){applyQueue(a.screen,3,0xB7A9,27);applyQueue(a.screen,3,0xB7C4,27);applyQueue(a.screen,3,0xB7DF,27);}
    pairPose=std::min(6,std::max(0,pairPose));
    a.spriteBanks[3]=bankByte(3,0xB91B+pairPose);
    int partner=pairPose==6?2:pairPose>=5?1:0;
    for(int i=0;i<4;++i){
        a.sprites.push_back({playerX+8*(i&1),112+16*(i/2),bankByte(3,0xB922+4*pairPose+i),0});
        auto attr=bankByte(3,0xB94A+4*partner+i);
        a.sprites.push_back({100+8*(i&1)-(i==1&&attr==0x41?1:0),112+16*(i/2),bankByte(3,0xB93E + 4*partner+i),attr});
    }
    a.sprites.push_back({120,96,bankByte(3,0xB98E + (banner?5:0)),2});
    return a;
}
PresentationFrame RetroGraphics::endingEpilogueAtTick(int tick) const {
    // B7FA: walk from x247 to132 over115 ticks; four/four/sixteen pose holds.
    // B45E another64 ticks before SFX9, then B96C runs every second tick.
    tick=std::max(0,tick);
    int x=std::max(132,247-tick),pose=0;
    if(tick<=115)pose=(tick>>3)&3;
    else if(tick<119)pose=2;
    else if(tick<123)pose=4;
    else pose=5;
    int pulse=std::max(0,(tick-203)/2);
    bool banner=tick>=270; // three queued rows B766 following 32 pulses
    if(banner&&pulse<63)pose=6;
    auto a=endingEpilogue(banner,pose,x);
    // B879/B8BB assign independent group OAM priorities. Pose4 uses partner0.
    std::vector<SpritePiece> pieces;
    for(int i=0;i<4;++i)pieces.push_back(a.sprites[2*i]);
    for(int i=0;i<4;++i)pieces.push_back(a.sprites[2*i+1]);
    uint8_t heart=bankByte(3,0xB98B);
    if(tick>=203){
        int idx=0;
        for(int i=0;i<6;++i)if(pulse>bankByte(3,0xB995+i))++idx;
        heart=bankByte(3,0xB98E + idx);
    }
    pieces.push_back({bankByte(3,0xB98D),int(bankByte(3,0xB98A))+1,heart,bankByte(3,0xB98C)});
    a.sprites=std::move(pieces);
    return a;
}

PresentationFrame RetroGraphics::interludeScreen(int floor,bool warp,int revealTokens) const {
    if(floor<1||floor>100)throw std::out_of_range("interlude floor");
    PresentationFrame a;
    auto& s=a.screen;int i=floor-1;
    int ptrTable=warp?0x8800:0x8000;
    int ptr=bankByte(8,ptrTable+2*i)|(int(bankByte(8,ptrTable+2*i+1))<<8);
    if(!ptr){a.present=false;return a;}
    int warpType=warp?bankByte(8,0x8701+2*i):0;
    if(warpType>2){a.present=false;return a;}
    a.present=true;a.messagePointer=ptr;a.destination=warp?int(bankByte(8,0x8700+2*i))+1:floor;
    std::fill_n(s.nametable.begin(),960,0x85);
    if(!warp){
        s.paletteIndex=5;
        std::fill_n(s.nametable.begin()+960,64,0xFF);
        applyQueue(s,2,0xB49F,0x2E);applyQueue(s,2,0xB4CD,0x2F);applyQueue(s,2,0xB4FC,0x14);
        addOam(a,2,0xB510,14);
    } else {
        s.backgroundBank=0x3E;s.backgroundBank2=2;s.paletteIndex=0x1E + warpType;
        a.spriteBanks[0]=0x31;
        applyQueue(s,2,0xB7BA,0xD2);
        if(warpType==1)applyQueue(s,2,0xB88C,0x15);
        if(warpType==2)applyQueue(s,2,0xB8A1,0x2F);
        for(int j=0;j<64;++j)s.nametable[960+j]=bankByte(2,0xB8D0+j);
        addOam(a,2,0xB910,13);
        if(warpType){a.sprites.erase(a.sprites.begin(),a.sprites.begin()+2);PresentationFrame tmp;addOam(tmp,2,0xB944,2);a.sprites.insert(a.sprites.begin(),tmp.sprites.begin(),tmp.sprites.end());}
    }
    // B94C message control: NUL pause, 5E row advance by 64, 5F end,
    // BF/F7 diacritic goes above current glyph then next byte remains at same column.
    int addr=warp?0x20EE:0x20C5,base=addr,line=0;
    for(int step=0;step<1024&&ptr<0xA000;++step){
        if(revealTokens>=0&&step>=revealTokens)break;
        uint8_t t=bankByte(8,ptr++);
        if(t==0x5F){a.complete=true;break;}
        if(t==0)continue;
        if(t==0x5E){addr=base+64*(++line);continue;}
        if(t==0xBF||t==0xF7){if(addr>=0x2020&&addr<0x23C0)s.nametable[addr-0x2020]=t;continue;}
        if(addr<0x2000||addr>=0x23C0)break;
        s.nametable[addr++-0x2000]=t;
    }
    return a;
}
PresentationFrame RetroGraphics::interludeAnimated(int floor,bool warp,int revealTokens,int animationTick,uint8_t blinkSeed) const {
    // B94C speaking animation: preserve existing static screen and reveal.
    auto a=interludeScreen(floor,warp,revealTokens);
    if(!a.present)return a;
    // Last actually emitted glyph drives mouth shape (diacritic goes above, then next token).
    int ptr=a.messagePointer,limit=revealTokens<0?1024:revealTokens;
    int last=-1;
    for(int i=0;i<limit&&ptr<0xA000;++i){
        int t=bankByte(8,ptr++);
        if(t==0x5F)break;
        if(t!=0&&t!=0x5E&&t!=0xBF&&t!=0xF7)last=t;
    }
    if(last>=0&&!a.complete){
        if(warp&&a.sprites.size()>=5){
            int q=bankByte(2,0xB68C + (last&0x7F)); 
            for(int i=0;i<3;++i)a.sprites[2+i].tile=bankByte(2,0xB70C + q+i);
        }else if(!warp&&a.sprites.size()>=3){
            a.sprites[2].tile=bankByte(2,0xB391+((last-0x61)&255));
        }
    }
    // B347 and B616 blink counters use original PRNG $73 supplied by caller.
    int t=std::max(0,animationTick);
    if(!warp&&a.sprites.size()>=2){
        int count=(blinkSeed&0x3C)|0x43;
        int cycle=count;
        if((t%cycle)>=cycle-2){
            PresentationFrame blink;addOam(blink,2,0xB548,2);
            a.sprites[0]=blink.sprites[0];a.sprites[1]=blink.sprites[1];
        }
    }else if(warp&&a.sprites.size()>=2){
        int kind=bankByte(8,0x8701+2*(floor-1));
        int ptr2=kind?0xB666:0xB65E;
        int period=(blinkSeed&0x5F)|0x20;
        int count=t<16?15-t:(period-1-(t-16)%period);
        int offset=count<8?count&6:0;
        a.sprites[0].tile=bankByte(2,ptr2+offset);
        a.sprites[1].tile=bankByte(2,ptr2+offset+1);
    }
    return a;
}

SpritePose RetroGraphics::deathPose(int counter,bool timeout,int specialCause) const {
    SpritePose p;
    counter=std::min(112,std::max(1,counter));
    for(int i=0;i<4;++i){
        int t=0,attr=0,dx=8*(i&1),dy=16*(i/2);
        if(specialCause>=1&&specialCause<=4){p.playerChrBank=0x1E;t=bankByte(8,0xBDD6+8*(specialCause-1)+2*i);attr=bankByte(8,0xBDD7+8*(specialCause-1)+2*i);}
        else if(counter<76){p.playerChrBank=bankByte(8,0xBEDB+((counter>>2)&7));int a=(counter&0x1C)+i;t=bankByte(8,0xBEE3+a);attr=bankByte(8,0xBF13+a);}
        else if(counter<80){p.playerChrBank=0x1C;t=bankByte(8,0xBF03+i);}
        else {p.playerChrBank=0x1E;dx+=bankByte(8,0xBF34+2*i);dy+=bankByte(8,0xBF33+2*i);t=bankByte(8,(counter<88?0xBF07:timeout?0xBF0F:0xBF0B)+i);}
        p.pieces.push_back({dx,dy,static_cast<uint8_t>(t),static_cast<uint8_t>(attr)});
    }
    return p;
}

int RetroGraphics::selectPlayerPose(int vx,int vy,int state,bool turn,uint8_t& acc) const {
    if(state&0x80) return (state&0x70)==0x40?15:(state&0x70)==0x20?16:14;
    if(state&0x70) return state==0x40?12:state==0x20?13:11;
    const bool zero=vx==0||vx==-1;
    if(zero) return turn?21:0;
    if(state||vy) {
        if(vx>0) return vx<32?10:18;
        return vx>=-31?5:17;
    }
    if(vx>0&&vx<24) return turn?20:10;
    if(vx<0&&vx>=-23) return turn?19:5;
    acc=static_cast<uint8_t>(acc+(std::abs(vx)>>5));
    return ((acc>>6)&3)+(vx>0?6:1);
}
SpritePose RetroGraphics::projectilePose(int attack,unsigned tick) const {
    SpritePose p;
    if(attack<0||attack>7) return p;
    int a=2*attack+((tick>>(attack>=4?2:1))&1);
    uint8_t attr=fixed(0xEB41+a);
    int t=0xEB21+4*attack+(tick&2);
    p.pieces.push_back({0,0,fixed(t),attr});
    p.pieces.push_back({8,0,fixed(t+1),attr});
    return p;
}
int RetroGraphics::fadePalette(unsigned counter) const {
    return fixed(0xDC60+((counter>>3)&3));
}
SpritePose RetroGraphics::timerHud(int time) const {
    SpritePose p;
    if(time<0||time>=256) return p;
    int place=100,x=216;
    bool started=false;
    for(int i=0;i<3;++i) {
        int digit=(time/place)%10;place/=10;
        if(digit||i==2)started=true;
        if(started){p.pieces.push_back({x,35,static_cast<uint8_t>(0x80+2*digit),2});} x+=8;
    }
    return p;
}
std::vector<uint8_t> RetroGraphics::scoreHud(unsigned score) const {
    // D6BD: eight BCD digits, leading blanks 85 except least significant, extra trailing zero.
    std::vector<uint8_t> result(9,0x60);
    for(int i=7;i>=0;--i){result[i]=uint8_t(0x60+score%10);score/=10;}
    for(int i=0;i<7&&result[i]==0x60;++i)result[i]=0x85;
    return result;
}
SpritePose RetroGraphics::playerPose(int pose,uint8_t extraAttr) const {
    if(pose<0||pose>=22) throw std::out_of_range("player pose");
    SpritePose result;
    result.playerChrBank=fixed(0xD1B3+pose);
    uint8_t attr=fixed(0xD1C9+pose)|extraAttr;
    for(int i=0;i<4;++i) result.pieces.push_back(
        {8*(i&1),16*(i>>1),fixed(0xD15B+4*pose+i),attr});
    return result;
}
SpritePose RetroGraphics::entityPose(int type,unsigned tick,int state,int direction,bool revealed) const {
    SpritePose pose;
    auto add=[&](int x,int y,int t,int a) {
        pose.pieces.push_back({x,y,static_cast<uint8_t>(t),static_cast<uint8_t>(a)});
    };
    if(type==0x0A||type==0x0B) { // E736, CA28
        for(int i=0;i<9;++i) add((i%3)*8,(i/3)*16,fixed(0xE782+i),i==7?0x41:1);
    } else if(type==0x0C) add(0,0,0xB6,1);
    else if(type==0x0D) { add(0,0,0xB2,1); add(8,0,0xB4,1); }
    else if(type==0x15) { // E92C/E96B: two prize OAM entries, table E97F; state = opened reward code
        if(state<0||state>15)return pose;
        int a=0xE97F+4*state;
        add(0,0,fixed(a+1),fixed(a));add(8,0,fixed(a+3),fixed(a+2));
    }
    else if(type==0x22||type==0x23) {
        int phase=(tick>>2)&3;
        int attr=actor(0xB305+(type-0x22)*4+phase);
        add(0,0,actor(0xB30D+phase),attr);
        add(8,0,actor(0xB311+phase),attr);
    } else if(type==0x07) {
        if(state<0||state>12) return pose;
        int t=actor(0xA564+state);
        if(!t) t=actor(0xA571+((tick>>2)&3));
        add(0,0,t,1); add(8,0,t,0x41);
    } else if(type==0x24 || type==0x29) {
        int dir=direction&1, attr=fixed(0xFBFA+dir), a;
        if(type==0x24) a=0xFBFC+4*dir+((tick>>2)&2);
        else a=0xFC04+12*dir+((tick%24)>>1&0x0C);
        add(0,0,fixed(a),attr); add(8,0,fixed(a+1),attr);
    } else if(type==0x21) {
        if(state<0||state>2) return pose;
        int dir=direction&1;
        int phase=(state<<4)|(tick&4);
        int attr=actor(0xB225+dir);
        for(int i=0;i<4;++i) {
            int xbase=0xB211+8*dir+2*i;
            int x=(int(actor(xbase))<<8)|actor(xbase+1);
            if(x>=32768) x-=65536;
            add(x,actor(0xB221+i),actor(0xB227+((8*dir+i)|phase)),attr);
        }
    } else if(type==0x05||type==0x3B) { // A0A6-A15B
        int dir=direction&1, attr=actor(0xA151+dir)|(type==0x3B?3:1);
        unsigned t=tick%192;
        bool visible=type!=0x3B || t<32 || ((t>=176|| (t>=32&&t<48)) && !(tick&1)) ||
            (((t>=160&&t<176)||(t>=48&&t<64)) && !(tick&3));
        for(int i=0;i<4;++i) add(8*(i&1),16*(i>>1),visible?actor(0xA153+4*dir+i):0xAE,attr);
    } else if(type==0x06||(type>=0x1B&&type<=0x1D)) { // A36C-A3D2
        int sub=type==6?0:type-0x1A;
        int ix=state==1?1+((tick>>1)&1):(state>=2&&state<=5?3+std::min(31u,tick/2):0);
        int t=actor(0xA3D3+ix)+((sub&2)?12:0);
        add(0,0,t,sub|2);add(8,0,t+2,sub|2);
    } else if(type==0x08||type==0x09||type==0x49) {
        int attr=((tick<<5)&0xC0)|2;
        add(0,0,0xB8+(tick&2),attr);add(8,0,0xB8+((~tick)&2),attr);
    } else if(type==0x25||type==0x2B||type==0x47||type==0x48) {
        int dir=direction&1, attr=actor(0xA7DF+dir+((type==0x2B||type==0x48)?2:0));
        int a=0xA7CF+8*dir+((tick>>1)&6);
        add(0,0,actor(a),attr);add(8,0,actor(a+1),attr);
    } else if(type==0x40||type==0x41) { // A7E3
        int key=2*((state&1)*2+(direction&1)), a=0xA834+2*key+((tick>>2)&2);
        add(0,0,actor(a),actor(0xA844+key));add(8,0,actor(a+1),actor(0xA845+key));
    } else if((type>=0x0E&&type<=0x11)||type==0x27||type==0x28) {
        int dir=direction&1;
        int attr=actor(((type&0x10)?0xA91B:0xA919)+dir);
        int a=(type==0x27||type==0x28)?0xA922+4*dir+(tick&2):
            ((type<0x10&&!revealed)?0xA920:0xA91D+dir);
        add(0,0,actor(a),attr);add(8,0,actor(a+1),attr);
    } else if(type==0x13||type==0x14) {
        int attr=1|((type-0x13)<<6);
        for(int i=0;i<6;++i) add((i%3)*8,(i/3)*16,actor(0xAB51+2*(tick&12)+i+(type==0x14?16:0)),attr);
    } else if(type==0x16) {
        add(0,0,state==1?0x81+((tick>>4)&14):(state==0?0x81:0x8F),2);
    } else if(type>=0x17&&type<=0x1A) { 
        int st=state&3;if(state==0&&type!=0x17)st=type-0x17;
        int attr=actor(0xADF9+2*st+((tick>>3)&1));
        int a=0xADD9+8*st+((tick>>1)&6);
        add(0,0,actor(a),attr);add(8,0,actor(a+1),attr);
    } else if(type==0x1E||type==0x1F) {
        int key=2*(type-0x1E)+(direction&1), a=actor(0xAEDA+key);
        for(int i=0;i<9;++i)add(8*(i%3),16*(i/3),actor(0xAF02+a+i),actor(0xAEDE + a+i));
    } else if(type==0x12||type==0x20) {
        int dir=direction&1, attr=actor(0xB0A2+dir);
        if(type==0x12) {
            int a=0xB0A4+8*dir+((tick>>1)&6);
            add(0,0,actor(a),attr);add(8,0,actor(a+1),attr);
        } else {
            int a=0xB082+16*dir+(tick&12);
            for(int i=0;i<4;++i)add(8*(i&1),16*(i>>1),actor(a+i),attr);
        }
    } else if(type==0x2A||type==0x42||type==0x50) {
        int dir=direction&1,attr=fixed(0xFBFA+dir);
        if(type==0x50) {
            int a=0xFC3C+4*dir+((tick>>2)&2);
            add(0,0,fixed(a),attr);add(8,0,fixed(a+1),attr);
        } else {
            int a=(type==0x2A?0xFC1C:0xFC2C)+8*dir+((tick>>2)&4);
            for(int i=0;i<4;++i) add(8*(i&1),type==0x42?0:16*(i>>1),fixed(a+i),
                type==0x42?attr|(i<2?2:1):attr);
        }
    } else if(type==0x31) {
        int n=state&3;
        add(0,0,actor(0xB40F+n),1);add(8,0,actor(0xB413+n),0x41);
    } else if(type==0x3C) {
        int a=4*(direction&1);
        for(int i=0;i<4;++i)add(8*(i&1),16*(i>>1),actor(0xB452+a+i),actor(0xB45A+a+i));
    } else if(type==0x4A||type==0x4B) {
        int n=type-0x4A,t=actor(0xB494+n),attr=actor(0xB492+n);
        add(0,0,t,attr);add(8,0,t+2,attr);
    } else if(type==0x4C||type==0x4D) {
        int a=(type==0x4C?tick:32-tick)&0x3E;
        add(0,0,bank0(0x9580+a),bank0(0x95C0+a));
        add(8,0,bank0(0x9581+a),bank0(0x95C1+a));
    } else if(type==0x26) {
        int st=state%6;if(st<0)st=0;
        int a=actor(0xB76F+st);
        if(!(st&0xFE))a|=(tick>>1)&12;
        for(int i=0;i<4;++i)add(8*(i&1),16*(i>>1),actor(0xB775+(a|i)),actor(0xB7A5+(st&1)));
    } else if(type==0x2F||type==0x3F) {
        int a=type==0x2F?(std::min(tick,36u)&0x3C):(std::min(tick,32u)&0x1C);
        for(int i=0;i<4;++i)add(8*(i&1),16*(i>>1),
            actor(type==0x2F?0xB88A+((a|i)>>1):0xBB38+(a|i)),
            actor(type==0x2F?0xB862+(a|i):0xBB18+(a|i)));
    } else if(type==0x30) {
        add(0,0,0xBD,3);add(8,0,0xBF,3);
        if(state!=2)add(4,16,0xBB,3);
    } else if(type==0x44||type==0x52) {
        int a=(tick>>1)&12;
        for(int i=0;i<4;++i)add(8*(i&1),16*(i>>1),actor(0xBCB6+a+i),actor(0xBCA6+a+i));
    } else if(type==0x3D||type==0x3E) {
        int dir=direction&1,a=8*dir,attr=actor(0xBD4B+dir);
        add(0,0,actor(0xBD4D+a),attr);
        for(int i=0;i<5;++i) {
            int dx=(actor(0xBDB2+a+i)<<8)|actor(0xBDBF+a+i);
            if(dx>=32768)dx-=65536;
            add(dx,actor(0xBDCC+a+i),actor(0xBD4E + a+i),attr);
        }
    } else if(type==0x39||type==0x3A||type==0x45||type==0x46||type==0x4E||type==0x4F) {
        int st=state%5;if(st<0)st=0;
        if(type>=0x4E) {
            for(int i=0;i<4;++i)add(8*(i&1),16*(i>>1),actor(0xBF70+4*st+i),actor(0xBF6C+i));
        } else {
            int dir=type==0x3A||type==0x46?1:direction&1;
            int a=0xBF23+4*st+2*dir,attr=actor((type<0x40?0xBF1F:0xBF21)+dir);
            add(0,0,actor(a),attr);add(8,0,actor(a+1),attr);
        }
    } else if(type==0x2E) {
        int dir=direction&1,a=fixed(0xED37+dir);
        for(int i=0;i<4;++i) {
            int q=a|4*i;
            int dx=(fixed(0xED17+q)<<8)|fixed(0xED18+q);
            int dy=(fixed(0xED19+q)<<8)|fixed(0xED1A+q);
            if(dx>=32768)dx-=65536;
            if(dy>=32768)dy-=65536;
            add(dx,dy,fixed(0xED39+(a|i|((tick>>1)&12))),fixed(0xED59+dir));
        }
    } else if(type==0x32||type==0x43) {
        int dir=direction&1;
        if(type==0x32) {
            int attr=fixed(0xEF1D+dir);
            if(state==0) {
                add(0,0,fixed(0xEF1F+dir),attr);add(8,0,fixed(0xEF20+dir),attr);
            } else for(int i=0;i<4;++i)add(8*(i&1),16*(i>>1),fixed(0xEF22+4*dir+i),attr);
        } else {
            int a=state==0?0:(tick&4)|((tick>=24)?8:0);
            for(int i=0;i<4;++i)add(8*(i&1),0,fixed(0xEF9C+a+i),fixed(0xEFAC+a+i));
        }
    } else if(type==0x2C||type==0x2D) {
        int dir=type-0x2C;
        add(0,0,fixed(0xF1C0+2*(std::min(3,std::max(0,state)))+(tick&1)),fixed(0xF1BE + dir));
        for(int i=0;i<8;++i) {
            int a=16*dir+2*i,dx=(fixed(0xF196+a)<<8)|fixed(0xF197+a);
            if(dx>=32768)dx-=65536;
            add(dx,fixed(0xF1B6+i),fixed(0xF1C8+i),fixed(0xF1BE + dir));
        }
    } else if(type==0x34||type==0x35) {
        int dir=direction&1,a=0xF28B+16*dir+((tick>>1)&12),attr=fixed(0xF289+dir);
        for(int i=0;i<3;++i)add(i*8,0,fixed(a+i),attr);
    } else if(type==0x36) {
        // F50B/F515/F51F: exact alternative tile pairs; state sequencing still caller-specific.
        int a=0xF551+((tick>>1)&2);
        if(state==0) {add(0,0,0x91,1);add(8,0,0x93,1);}
        else if(state==1){add(0,0,0x95,1);add(8,0,0x97,1);}
        else {add(0,0,fixed(a),1);add(8,0,fixed(a+1),1);}
    } else if(type==0x37||type==0x38) {
        int st=state%7;if(st<0)st=0;
        int a=0;
        switch(st){case 0:a=tick&12;break;case 1:a=16|((tick>>2)&4);break;case 2:a=24;break;
        case 3:a=28+((tick>>2)&4);break;case 4:a=36+((tick>>1)&4);break;
        case 5:a=44+(tick&28);break;case 6:a=76+((tick>>1)&4);break;}
        a|=2*(direction&1);
        int attr=fixed(0xF763+(direction&1));
        add(0,0,fixed(0xF70F+a),attr);add(8,0,fixed(0xF710+a),attr);
    } else if(type==0x51) {
        int st=std::min(4,std::max(0,state));
        for(int i=0;i<7;++i){
            int dy=(fixed(0xFD3F+i)<<8)|fixed(0xFD46+i);
            if(dy>=32768)dy-=65536;
            add(fixed(0xFD38+i),dy,fixed(0xFD54+8*st+i),fixed(0xFD4D+i));
        }
    } else if(type==0x33) {
        // Special floor-60 three-piece arrangement (F810/F870).
        add(0,0,0x6D,2); add(-4,16,0x69,3); add(4,16,0x6B,3);
    }
    return pose;
}
}
