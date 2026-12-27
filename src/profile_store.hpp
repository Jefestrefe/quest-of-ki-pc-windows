#pragma once
#include "game.hpp"
#include <array>
#include <cstdint>
#include <vector>
#include <string>
#include <fstream>
#include <filesystem>
#include <optional>
#include <algorithm>
#ifdef _WIN32
#include <windows.h>
#endif
namespace ki_profile {
constexpr char RomHash[]="8984C0453677702A581323F848050DCCCEEFE6694EDBCE87A67C3452ED563AE6";
constexpr uint32_t Schema=1,MaxFile=2048;
enum class Status { Empty,Valid,Recovered,Corrupt };
struct Payload {
 ki::GameCheckpoint core{};
 std::array<uint8_t,101> floors{};
 uint32_t deaths=0,revealTicks=0;
 bool bonusUnlocked=false;
 int warpFrom=0,warpTo=0;
};
struct Loaded { Status status=Status::Empty; std::optional<Payload> payload; };
inline bool valid(const Payload& p){
 using M=ki::GameCheckpointMode;
 if(!ki::Game::validCheckpoint(p.core)||p.floors[0]!=0||p.deaths>1000000||p.revealTicks>180||(!p.bonusUnlocked&&p.revealTicks))return false;
 for(int f=1;f<=100;++f)if(p.floors[f]>3||(!p.bonusUnlocked&&f>60&&p.floors[f]))return false;
 if(!p.bonusUnlocked&&(p.core.floor>60||(p.core.targetFloor>60&&p.core.mode!=M::CampaignInterlude)))return false;
 if((p.warpFrom!=0)!=(p.warpTo!=0))return false;
 if(p.warpFrom&&(p.warpFrom<1||p.warpFrom>100||p.warpTo<1||p.warpTo>100||ki::Progression::warpDestination(p.warpFrom)!=p.warpTo))return false;
 return true;
}
inline uint32_t crc32(const uint8_t* data,size_t n){
 uint32_t c=0xffffffffu;for(size_t i=0;i<n;i++){c^=data[i];for(int bit=0;bit<8;bit++)c=(c>>1)^((c&1)?0xedb88320u:0);}return c^0xffffffffu;
}
inline void put(std::vector<uint8_t>& b,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)b.push_back(uint8_t(v>>(8*i)));}
inline std::vector<uint8_t> encode(int slot,const Payload& p){
 if(slot<1||slot>3||!valid(p))return {};
 std::vector<uint8_t> b;const char magic[]="KISAVE9";
 b.insert(b.end(),magic,magic+7);put(b,Schema,4);b.insert(b.end(),RomHash,RomHash+64);put(b,slot,1);
 const auto& c=p.core;put(b,int(c.mode),1);put(b,c.floor,2);put(b,c.targetFloor,2);put(b,c.lives,4);put(b,c.score,8);put(b,c.ticks,8);
 put(b,c.extraLifeAwarded?1:0,1);put(b,c.randomIndex,1);put(b,c.regularClears,4);put(b,c.warpsStarted,4);put(b,c.enemiesOmittedOnRetry.size(),1);
 for(int x:c.enemiesOmittedOnRetry)put(b,x,1);
 b.insert(b.end(),p.floors.begin(),p.floors.end());put(b,p.deaths,4);put(b,p.revealTicks,4);put(b,p.bonusUnlocked?1:0,1);put(b,p.warpFrom,2);put(b,p.warpTo,2);put(b,crc32(b.data(),b.size()),4);return b;
}
inline std::optional<Payload> decode(int slot,const std::vector<uint8_t>& b){
 if(slot<1||slot>3||b.size()<7+4+64+1+4||b.size()>MaxFile)return {};
 if(!std::equal(b.begin(),b.begin()+7,"KISAVE9")||!std::equal(b.begin()+11,b.begin()+75,RomHash))return {};
 size_t i=7,limit=b.size()-4;bool ok=true;
 auto take=[&](unsigned n){uint64_t v=0;if(i+n>limit){ok=false;return v;}for(unsigned k=0;k<n;k++)v|=uint64_t(b[i++])<<(8*k);return v;};
 if(take(4)!=Schema)return {};i+=64;if(take(1)!=unsigned(slot))return {};
 uint32_t written=0;for(int k=0;k<4;k++)written|=uint32_t(b[limit+k])<<(8*k);
 if(written!=crc32(b.data(),limit))return {};
 Payload p;auto& c=p.core;auto mode=take(1);if(mode>6)return {};c.mode=static_cast<ki::GameCheckpointMode>(mode);
 c.floor=int(take(2));c.targetFloor=int(take(2));auto lives=take(4);if(lives>10000)return {};c.lives=int(lives);
 c.score=take(8);c.ticks=take(8);auto extra=take(1);if(extra>1)return {};c.extraLifeAwarded=extra!=0;c.randomIndex=uint8_t(take(1));
 auto clears=take(4),warps=take(4);if(clears>0x7fffffffu||warps>0x7fffffffu)return {};c.regularClears=int(clears);c.warpsStarted=int(warps);
 auto no=take(1);if(no>54)return {};for(size_t k=0;k<no;k++)c.enemiesOmittedOnRetry.push_back(int(take(1)));
 for(auto& f:p.floors)f=uint8_t(take(1));p.deaths=uint32_t(take(4));p.revealTicks=uint32_t(take(4));auto unlock=take(1);if(unlock>1)return {};p.bonusUnlocked=unlock!=0;p.warpFrom=int(take(2));p.warpTo=int(take(2));
 if(!ok||i!=limit||!valid(p))return {};return p;
}
inline std::vector<uint8_t> readBytes(const std::filesystem::path& path){
 std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)return {};auto n=in.tellg();if(n<=0||n>MaxFile)return {};
 std::vector<uint8_t> b(static_cast<size_t>(n));in.seekg(0);in.read(reinterpret_cast<char*>(b.data()),n);if(!in)return {};return b;
}
inline std::filesystem::path file(const std::filesystem::path& dir,int slot){return dir/(L"profile-"+std::to_wstring(slot)+L".kisave");}
inline std::filesystem::path backup(const std::filesystem::path& f){auto b=f;b+=L".bak";return b;}
inline Loaded load(const std::filesystem::path& dir,int slot){
 if(slot<1||slot>3)return {Status::Corrupt,{}};
 auto f=file(dir,slot),b=backup(f);std::error_code ec;
 bool exists=std::filesystem::exists(f,ec);if(ec)return {Status::Corrupt,{}};
 bool hasBackup=std::filesystem::exists(b,ec);if(ec)return {Status::Corrupt,{}};
 if(exists){auto p=decode(slot,readBytes(f));if(p)return {Status::Valid,std::move(p)};}
 if(hasBackup){auto p=decode(slot,readBytes(b));if(p)return {Status::Recovered,std::move(p)};}
 return {(exists||hasBackup)?Status::Corrupt:Status::Empty,{}};
}
#ifdef _WIN32
inline bool atomicBytes(const std::filesystem::path& target,const std::vector<uint8_t>& bytes){
 if(bytes.empty())return false;
 auto tmp=target;tmp+=L".pending-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
 HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_WRITE_THROUGH,nullptr);
 if(h==INVALID_HANDLE_VALUE)return false;
 DWORD wrote=0;bool good=WriteFile(h,bytes.data(),DWORD(bytes.size()),&wrote,nullptr)&&wrote==bytes.size()&&FlushFileBuffers(h);CloseHandle(h);
 if(good)good=MoveFileExW(tmp.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
 // Failed temp does not replace the previous checkpoint. Remove only own temp.
 if(!good)DeleteFileW(tmp.c_str());return good;
}
inline bool save(const std::filesystem::path& dir,int slot,const Payload& p){
 if(slot<1||slot>3||dir.empty())return false;auto bytes=encode(slot,p);if(bytes.empty())return false;
 std::error_code ec;std::filesystem::create_directories(dir,ec);if(ec)return false;auto f=file(dir,slot);
 // Retain the last valid primary as backup; a corrupt primary never replaces a good backup.
 auto prior=readBytes(f);if(decode(slot,prior)&&!atomicBytes(backup(f),prior))return false;
 return atomicBytes(f,bytes);
}
#endif
}
