#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <memory>
namespace ki {
struct RaceSnapshot { uint16_t floor=1; int32_t x=0,y=0; uint8_t pose=0,facing=0,lives=4; uint16_t time=0,progress=0; bool finished=false,visible=false; };
struct RacePeer { uint32_t id=0; RaceSnapshot state; bool online=false; uint32_t elapsedMs=0; std::string nickname; };
// peers() includes self. All times measured relative to local countdown receipt;
// finish timestamps assigned by host. No reconnect during a started race.
class RaceNet {
 struct Impl; std::unique_ptr<Impl> p;
public:
 RaceNet(); ~RaceNet();
 RaceNet(const RaceNet&)=delete; RaceNet& operator=(const RaceNet&)=delete;
 bool host(std::string address,uint16_t port,std::string code={},std::string nickname={});
 bool join(std::string address,uint16_t port,std::string code={},std::string nickname={});
 bool setLocalSkin(const std::vector<uint8_t>& skin);
 const std::vector<uint8_t>* remoteSkin(uint32_t id) const;
 uint64_t skinRevision(uint32_t id) const;
 void poll(); void publish(const RaceSnapshot&);
 bool start(); bool started() const; int countdownMs() const;
 uint32_t elapsedMs() const; uint32_t localId() const;
 std::vector<RacePeer> peers() const; bool connected() const;
 std::string error() const; void close();
};
}
