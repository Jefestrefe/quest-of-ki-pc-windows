#include "race.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <deque>
#include <limits>
#include <climits>
#include <atomic>
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
using Sock=SOCKET;
const Sock invalid=INVALID_SOCKET;
static bool wouldBlock(){auto e=WSAGetLastError();return e==WSAEWOULDBLOCK||e==WSAEINPROGRESS||e==WSAEALREADY;}
static void shut(Sock s){if(s!=invalid)closesocket(s);}
static bool nonblock(Sock s){u_long x=1;return ioctlsocket(s,FIONBIO,&x)==0;}
static int initSockets(){WSADATA data;return WSAStartup(MAKEWORD(2,2),&data);}
#else
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <errno.h>
using Sock=int;
const Sock invalid=-1;
static bool wouldBlock(){return errno==EWOULDBLOCK||errno==EAGAIN||errno==EINPROGRESS||errno==EALREADY;}
static void shut(Sock s){if(s!=invalid)::close(s);}
static bool nonblock(Sock s){return fcntl(s,F_SETFL,fcntl(s,F_GETFL,0)|O_NONBLOCK)==0;}
static int initSockets(){return 0;}
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
namespace ki {
namespace {
using Clock=std::chrono::steady_clock;
constexpr size_t N=36;
using Packet=std::array<uint8_t,N>;
constexpr uint8_t Hello=1, Welcome=2, Snapshot=3, State=4, Start=5, Reject=6, Name=7, SkinStart=8, SkinChunk=9, SkinEnd=10;
void put(Packet& b,int i,uint32_t v){for(int k=0;k<4;k++)b[i+k]=uint8_t(v>>(k*8));}
uint32_t get(const Packet& b,int i){uint32_t n=0;for(int k=0;k<4;k++)n|=uint32_t(b[i+k])<<(8*k);return n;}
Packet msg(uint8_t kind,uint32_t id=0){Packet b{};b[0]='K';b[1]='R';b[2]=4;b[3]=kind;put(b,4,id);return b;}
bool valid(const RaceSnapshot&s){return s.floor>=1&&s.floor<=100&&s.x>=-4096&&s.x<=4096&&s.y>=-4096&&s.y<=4096&&s.pose<=21&&s.facing<=1&&s.lives<=99&&s.time<=999&&s.progress<=2;}
Packet encode(uint8_t type,const RacePeer&p){auto b=msg(type,p.id);put(b,8,p.elapsedMs);put(b,12,uint32_t(p.state.x));put(b,16,uint32_t(p.state.y));b[20]=uint8_t(p.state.floor);b[21]=p.state.pose;b[22]=p.state.facing;b[23]=p.state.lives;b[24]=uint8_t(p.state.time);b[25]=uint8_t(p.state.time>>8);b[26]=uint8_t(p.state.progress);b[27]=uint8_t((p.state.finished?1:0)|(p.state.visible?2:0)|(p.online?4:0));return b;}
bool decode(const Packet&b,RacePeer&p){p.id=get(b,4);p.elapsedMs=get(b,8);p.state.x=int32_t(get(b,12));p.state.y=int32_t(get(b,16));p.state.floor=b[20];p.state.pose=b[21];p.state.facing=b[22];p.state.lives=b[23];p.state.time=uint16_t(b[24]|(uint16_t(b[25])<<8));p.state.progress=b[26];p.state.finished=b[27]&1;p.state.visible=b[27]&2;p.online=b[27]&4;return b[27]<=7&&valid(p.state);}
// Host is explicit private/local IPv4 or allowed IPv6 literal. Join can use public IPv4 or DNS.
struct Endpoint { sockaddr_storage addr{}; int len=0; int family=AF_INET; bool global=false; };
bool endpoint(const std::string& input, Endpoint& out,uint16_t port,bool outbound=false){
 if(!port||input.empty()||input.size()>80)return false;
 std::string s=input; if(s.front()=='['){if(s.size()<3||s.back()!=']')return false;s=s.substr(1,s.size()-2);}
 sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(port);
 if(inet_pton(AF_INET,s.c_str(),&a.sin_addr)==1){auto v=ntohl(a.sin_addr.s_addr);bool local=(v>>24)==127||(v>>24)==10||(v>>20)==0xac1||(v>>16)==0xc0a8||(v>>16)==0xa9fe;if(!local&&(!outbound||(v>>24)==0||(v>>24)>=224))return false;std::memcpy(&out.addr,&a,sizeof(a));out.len=sizeof(a);out.family=AF_INET;out.global=!local;return true;}
 uint32_t scope=0;auto i=s.find('%');if(i!=std::string::npos){auto suffix=s.substr(i+1);if(suffix.empty()||suffix.size()>10)return false;uint64_t n=0;for(char ch:suffix){if(ch<'0'||ch>'9')return false;n=n*10+(ch-'0');if(n>UINT32_MAX)return false;}if(n==0)return false;scope=uint32_t(n);s=s.substr(0,i);}
 sockaddr_in6 a6{};a6.sin6_family=AF_INET6;a6.sin6_port=htons(port);a6.sin6_scope_id=scope;
 if(inet_pton(AF_INET6,s.c_str(),&a6.sin6_addr)!=1)return false;
 const auto* b=reinterpret_cast<const uint8_t*>(&a6.sin6_addr);
 bool loop=true;for(int k=0;k<15;++k)loop&=b[k]==0;loop&=b[15]==1;
 bool ula=(b[0]&0xfe)==0xfc, global=(b[0]&0xe0)==0x20, link=b[0]==0xfe&&(b[1]&0xc0)==0x80;
 if(!(loop||ula||global||link)||((scope!=0)!=link))return false;
 std::memcpy(&out.addr,&a6,sizeof(a6));out.len=sizeof(a6);out.family=AF_INET6;out.global=global;return true;
}
bool validHostname(const std::string& h){
 if(h.empty()||h.size()>253)return false;
 bool hasLetter=false;size_t label=0;
 for(size_t i=0;i<h.size();++i){char c=h[i];
  if(c=='.'){if(!label||h[i-1]=='-')return false;label=0;continue;}
  bool letter=(c>='A'&&c<='Z')||(c>='a'&&c<='z');hasLetter|=letter;
  if(!letter&&!(c>='0'&&c<='9')&&c!='-')return false;
  if(!label&&c=='-')return false;
  if(++label>63)return false;
 }
 return hasLetter&&h.back()!='-';
}
// Resolve at most one user-requested hostname concurrently, off-frame. The worker
// owns result storage; cancellation abandons it without waiting for OS DNS.
struct DnsJob{std::atomic<bool> done{false};std::vector<Endpoint> results;};
std::atomic<bool> dnsBusy{false};
std::shared_ptr<DnsJob> resolveAsync(std::string name,uint16_t port){
 bool expected=false;if(!dnsBusy.compare_exchange_strong(expected,true))return {};
 auto job=std::make_shared<DnsJob>();
 try {std::thread([job,name=std::move(name),port](){
   addrinfo hints{};hints.ai_family=AF_UNSPEC;hints.ai_socktype=SOCK_STREAM;hints.ai_protocol=IPPROTO_TCP;
   addrinfo* list=nullptr;auto service=std::to_string(port);
   if(getaddrinfo(name.c_str(),service.c_str(),&hints,&list)==0){
    for(auto* cur=list;cur&&job->results.size()<4;cur=cur->ai_next){
     char buf[INET6_ADDRSTRLEN]{};std::string literal;
     if(cur->ai_family==AF_INET&&cur->ai_addrlen>=sizeof(sockaddr_in)){auto* a=reinterpret_cast<const sockaddr_in*>(cur->ai_addr);if(!inet_ntop(AF_INET,&a->sin_addr,buf,sizeof(buf)))continue;literal=buf;}
     else if(cur->ai_family==AF_INET6&&cur->ai_addrlen>=sizeof(sockaddr_in6)){auto* a=reinterpret_cast<const sockaddr_in6*>(cur->ai_addr);if(!inet_ntop(AF_INET6,&a->sin6_addr,buf,sizeof(buf)))continue;literal=buf;if(a->sin6_scope_id)literal+="%"+std::to_string(a->sin6_scope_id);}
     else continue;
     Endpoint ep;if(endpoint(literal,ep,port,true))job->results.push_back(ep);
    }freeaddrinfo(list);
   }
   // Tunnel providers commonly publish IPv4; prefer it when DNS gives both.
   std::stable_sort(job->results.begin(),job->results.end(),[](const Endpoint& a,const Endpoint& b){return a.family==AF_INET&&b.family!=AF_INET;});
   job->done.store(true,std::memory_order_release);dnsBusy.store(false,std::memory_order_release);
  }).detach();}catch(...){dnsBusy=false;return {};}
 return job;
}
bool allowedRemote(const sockaddr_storage& addr,int family,bool hostGlobal){
 if(addr.ss_family!=family)return false;
 if(family==AF_INET){auto v=ntohl(reinterpret_cast<const sockaddr_in*>(&addr)->sin_addr.s_addr);return (v>>24)==127||(v>>24)==10||(v>>20)==0xac1||(v>>16)==0xc0a8||(v>>16)==0xa9fe;}
 const auto* b=reinterpret_cast<const uint8_t*>(&reinterpret_cast<const sockaddr_in6*>(&addr)->sin6_addr);
 bool loop=true;for(int k=0;k<15;++k)loop&=b[k]==0;loop&=b[15]==1;
 bool global=(b[0]&0xe0)==0x20;return loop||(b[0]&0xfe)==0xfc||(b[0]==0xfe&&(b[1]&0xc0)==0x80)||(hostGlobal&&global);
}
bool validCode(const std::string& c,bool mandatory){if(c.empty())return !mandatory;if(c.size()<8||c.size()>20)return false;for(char x:c)if(!((x>='A'&&x<='Z')||(x>='a'&&x<='z')||(x>='0'&&x<='9')))return false;return true;}
Packet hello(const std::string&c){auto b=msg(Hello);b[8]=uint8_t(c.size());std::copy(c.begin(),c.end(),b.begin()+9);return b;}
bool codeMatches(const Packet&b,const std::string&c){if(b[8]>20||b[8]!=c.size()||get(b,4)!=0)return false;for(size_t i=0;i<c.size();++i)if(b[9+i]!=uint8_t(c[i]))return false;for(size_t i=9+c.size();i<N;++i)if(b[i])return false;return true;}
bool validNick(const std::string& n,const std::string& code={},bool allowEmpty=true){
 if(n.empty())return allowEmpty;
 if(n.size()>12||(!code.empty()&&n==code)||n.front()==' '||n.back()==' ')return false;
 for(char x:n)if(!((x>='A'&&x<='Z')||(x>='a'&&x<='z')||(x>='0'&&x<='9')||x=='-'||x=='_'||x==' '))return false;
 return true;
}
std::string lowerNick(std::string n){for(auto& x:n)if(x>='A'&&x<='Z')x=char(x-'A'+'a');return n;}
std::string defaultNick(uint32_t id){return "Jugador "+std::to_string(id);}
bool reservedNick(const std::string& n){for(uint32_t id=1;id<=4;++id)if(lowerNick(n)==lowerNick(defaultNick(id)))return true;return false;}
Packet namePacket(uint32_t id,const std::string& n){auto b=msg(Name,id);b[8]=uint8_t(n.size());std::copy(n.begin(),n.end(),b.begin()+9);return b;}
bool unpackNick(const Packet& b,std::string& n){if(b[8]>12)return false;for(size_t i=9+b[8];i<N;++i)if(b[i])return false;n.assign(reinterpret_cast<const char*>(b.data()+9),b[8]);return validNick(n);}
void noDelay(Sock s){int one=1;setsockopt(s,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&one),sizeof(one));}

constexpr size_t MaxSkin=557072, MaxChunk=4096;
using Skin=std::vector<uint8_t>;
using Blob=std::shared_ptr<const Skin>;
bool validSkin(const Skin& b){
 if(b.size()<12||b.size()>MaxSkin||b[0]!='K'||b[1]!='I'||b[2]!='S'||(b[3]!='1'&&b[3]!='2'))return false;
 unsigned frames=b[3]=='2'?34:22, header=b[3]=='2'?16:12, d=b[4];
 if(b.size()<header||d<16||d>64||b[5]>d||b[6]>d||b[7])return false;
 size_t frameBytes=size_t(d)*d*4;if(b.size()!=header+frames*frameBytes)return false;
 uint64_t mask=0;for(unsigned i=8;i<header;i++)mask|=uint64_t(b[i])<<(8*(i-8));
 if(!mask||(mask>>frames))return false;
 for(unsigned f=0;f<frames;f++)if(mask&(UINT64_C(1)<<f)){bool visible=false;for(size_t k=header+f*frameBytes+3;k<header+(f+1)*frameBytes;k+=4)visible|=b[k]!=0;if(!visible)return false;}
 return true;
}
bool canonicalize(Skin& b){
 unsigned frames=b[3]=='2'?34:22, header=b[3]=='2'?16:12,d=b[4];size_t bytes=size_t(d)*d*4;
 uint64_t mask=0;for(unsigned i=8;i<header;i++)mask|=uint64_t(b[i])<<(8*(i-8));bool changed=false;
 for(unsigned f=0;f<frames;f++)for(size_t k=header+f*bytes;k<header+(f+1)*bytes;k+=4){
  if(!(mask&(UINT64_C(1)<<f))){for(size_t j=k;j<k+4;j++)if(b[j]){b[j]=0;changed=true;}}
  else if(!b[k+3]){for(size_t j=k;j<k+3;j++)if(b[j]){b[j]=0;changed=true;}}
 }
 return changed;
}
uint32_t crc32(const Skin& b){uint32_t c=0xffffffffu;for(uint8_t x:b){c^=x;for(int i=0;i<8;i++)c=(c>>1)^(0xedb88320u&uint32_t(0-int(c&1)));}return ~c;}
struct SkinRx{uint32_t id=0,crc=0;size_t received=0,remaining=0;Skin data;Clock::time_point started{};};
struct SkinTx{uint32_t id=0;uint64_t rev=0;size_t offset=0;Blob blob;bool startSent=false;};
struct Conn{Sock fd=invalid;uint32_t id=0;Packet input{};size_t pos=0;std::deque<Packet> out;size_t sent=0;Clock::time_point created=Clock::now(),last=created;bool dialing=false,authenticated=false,closing=false;
 SkinRx rx;SkinTx tx;std::array<uint64_t,4> skinSent{};std::array<Clock::time_point,4> lastSkinStart{};
 std::vector<uint8_t> bulk;size_t bulkPos=0;Clock::time_point nextBulk{};
 };
void queue(Conn& c,const Packet& b){if(c.fd==invalid)return;if(b[3]==State||b[3]==Snapshot){for(size_t i=c.out.size();i>0;--i){if(i==1&&c.sent)break;auto& old=c.out[i-1];if(old[3]==b[3]&&get(old,4)==get(b,4)){old=b;return;}}}if(c.out.size()<32)c.out.push_back(b);else {shut(c.fd);c.fd=invalid;}}
}
struct RaceNet::Impl{
 bool isHost=false,active=false,go=false;Sock listener=invalid;uint32_t self=0;std::array<RacePeer,4> roster{};std::vector<Conn> conns;std::string err,roomCode,localNick;int family=AF_INET;bool hostGlobal=false;
 Clock::time_point epoch{},lastPublish{},lastHeartbeat{},dnsDeadline{};std::shared_ptr<DnsJob> dns;
 RaceSnapshot local{}; bool dirty=true;
 Blob localSkin;std::array<Blob,4> skinCache{};std::array<uint64_t,4> skinRev{};std::array<uint32_t,4> skinCrc{};uint64_t skinSeq=0;
 void storeSkin(uint32_t id,Blob b,uint32_t crc=0){if(id<1||id>4)return;skinCrc[id-1]=crc;skinCache[id-1]=std::move(b);skinRev[id-1]=++skinSeq;}
 void clearRemoteSkins(){for(uint32_t i=1;i<=4;i++)if(i!=self)storeSkin(i,{});}

 void closeAll(){shut(listener);listener=invalid;for(auto& c:conns)shut(c.fd);conns.clear();active=isHost=go=false;self=0;roster={};localSkin.reset();for(auto& b:skinCache)b.reset();for(auto& r:skinRev)r=0;dns.reset();roomCode.clear();localNick.clear();family=AF_INET;hostGlobal=false;local={};dirty=true;lastPublish={};lastHeartbeat={};}
 uint32_t elapsed()const{if(!go)return 0;auto d=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-epoch).count();return uint32_t(std::clamp<int64_t>(d,0,UINT32_MAX));}
 RacePeer& slot(uint32_t id){return roster[id-1];}
 void broadcast(const Packet& b){for(auto& c:conns)if(c.id)queue(c,b);}
 void drop(Conn& c){shut(c.fd);c.fd=invalid;}
 void setLocal(const RaceSnapshot&s){if(!self||!valid(s))return;auto& p=slot(self);if(p.state.finished)return;p.state=s;if(!go||Clock::now()<epoch||p.state.floor!=100)p.state.finished=false;if(p.state.finished)p.elapsedMs=elapsed();p.online=true;}
 void reject(Conn& c,uint8_t reason){auto b=msg(Reject);b[8]=reason;queue(c,b);c.closing=true;}
 void sendHello(Conn& c){queue(c,hello(roomCode));queue(c,namePacket(0,localNick));}
 std::string chooseNick(uint32_t id,std::string n){if(n.empty()||reservedNick(n))return defaultNick(id);for(auto& v:roster)if(v.online&&v.id!=id&&lowerNick(v.nickname)==lowerNick(n))return defaultNick(id);return n;}
 bool skinPacket(Conn& c,const Packet& b){
  if(b[3]!=SkinStart&&b[3]!=SkinChunk&&b[3]!=SkinEnd)return false;
  uint32_t id=get(b,4);bool authority=isHost?(c.id&&c.id==id):(self&&id!=self&&id>=1&&id<=4&&slot(id).id==id&&slot(id).online);
  if(!authority||id<1||id>4){drop(c);return true;}
  for(size_t i=16;i<N;i++)if(b[i]){drop(c);return true;}
  auto& rx=c.rx;
  if(b[3]==SkinStart){
   uint32_t n=get(b,8),crc=get(b,12);auto now=Clock::now();
   if(n>MaxSkin||(n&&n<12)||(!n&&crc)||now-c.lastSkinStart[id-1]<std::chrono::milliseconds(200)){drop(c);return true;}
   c.lastSkinStart[id-1]=now;rx={};
   if(!n){storeSkin(id,{});return true;}
   rx.id=id;rx.crc=crc;rx.data.resize(n);rx.started=now;return true;
  }
  if(rx.id!=id||rx.remaining){drop(c);return true;}
  if(b[3]==SkinChunk){uint32_t pos=get(b,8),n=get(b,12);if(pos!=rx.received||!n||n>MaxChunk||n>rx.data.size()-rx.received){drop(c);return true;}rx.remaining=n;return true;}
  if(get(b,8)||get(b,12)||rx.received!=rx.data.size()||crc32(rx.data)!=rx.crc||!validSkin(rx.data)){drop(c);return true;}
  if(canonicalize(rx.data))rx.crc=crc32(rx.data);storeSkin(id,std::make_shared<const Skin>(std::move(rx.data)),rx.crc);rx={};return true;
 }
 // Construct only one bounded chunk at a time. Game/handshake packets always
 // take priority between chunks. Delay payload by size at 128KiB/s per socket.
 bool nextSkin(Conn& c){
  if(!c.id||c.closing||Clock::now()<c.nextBulk)return false;
  auto& tx=c.tx;
  if(tx.id&&tx.rev!=skinRev[tx.id-1])tx={};
  if(!tx.id){for(uint32_t id=1;id<=4;id++){if((isHost?id!=c.id:id==self)&&skinRev[id-1]&&skinRev[id-1]!=c.skinSent[id-1]&&slot(id).id==id&&slot(id).online){tx.id=id;tx.rev=skinRev[id-1];tx.blob=skinCache[id-1];break;}}}
  if(!tx.id)return false;
  Packet b;size_t n=0;
  if(!tx.startSent){b=msg(SkinStart,tx.id);put(b,8,tx.blob?uint32_t(tx.blob->size()):0);put(b,12,tx.blob?skinCrc[tx.id-1]:0);tx.startSent=true;if(!tx.blob){c.skinSent[tx.id-1]=tx.rev;tx={};}c.nextBulk=Clock::now()+std::chrono::milliseconds(210);}
  else if(tx.offset<tx.blob->size()){n=std::min(MaxChunk,tx.blob->size()-tx.offset);b=msg(SkinChunk,tx.id);put(b,8,uint32_t(tx.offset));put(b,12,uint32_t(n));}
  else{b=msg(SkinEnd,tx.id);c.skinSent[tx.id-1]=tx.rev;tx={};}
  c.bulk.assign(b.begin(),b.end());if(n){c.bulk.insert(c.bulk.end(),tx.blob->begin()+tx.offset,tx.blob->begin()+tx.offset+n);tx.offset+=n;c.nextBulk=Clock::now()+std::chrono::microseconds((n+N)*1000000/131072);}
  c.bulkPos=0;return true;
 }
 void handle(Conn& c,const Packet& b){
  if(c.closing)return;
  if(b[0]!='K'||b[1]!='R'){drop(c);return;}
  if(b[2]!=4){if(isHost)reject(c,1);else{err="Incompatible race protocol: both players need skin-sharing v4 build";drop(c);}return;}
  if(skinPacket(c,b))return;
  if(isHost){
   if(b[3]==Hello&&!c.id&&!c.authenticated&&!go){if(!codeMatches(b,roomCode)){reject(c,2);return;}c.authenticated=true;return;}
   if(b[3]==Name&&!c.id&&c.authenticated&&!go){
    std::string n;if(get(b,4)!=0||!unpackNick(b,n)||!validNick(n,roomCode)){reject(c,3);return;}
    uint32_t id=0;for(unsigned i=1;i<4;i++)if(!roster[i].online){id=i+1;break;}if(!id){reject(c,4);return;}
    c.id=id;slot(id)={id,{},true,0,chooseNick(id,n)};queue(c,msg(Welcome,id));
    for(auto& p:roster)if(p.id){queue(c,namePacket(p.id,p.nickname));queue(c,encode(State,p));}
    broadcast(namePacket(id,slot(id).nickname));broadcast(encode(State,slot(id)));return;
   }
   if(b[3]!=Snapshot||!c.id){drop(c);return;}RacePeer v;if(!decode(b,v)||v.id!=c.id){drop(c);return;}auto&p=slot(c.id);if(p.state.finished)return;p.state=v.state;p.online=true;if(!go||Clock::now()<epoch||p.state.floor!=100)p.state.finished=false;if(p.state.finished)p.elapsedMs=elapsed();broadcast(encode(State,p));
  }else{
   if(b[3]==Reject&&!self){switch(b[8]){case 1:err="Incompatible race protocol: both players need skin-sharing v4 build";break;case 2:err="Incorrect room code";break;case 3:err="Invalid nickname";break;default:err="Room full or unavailable";break;}drop(c);return;}
   if(b[3]==Welcome&&!self){uint32_t id=get(b,4);if(id<2||id>4){drop(c);return;}self=id;c.id=id;slot(id)={id,{},true,0,defaultNick(id)};if(localSkin)storeSkin(id,localSkin,crc32(*localSkin));return;}
   if(b[3]==Name&&self){uint32_t id=get(b,4);std::string n;if(id<1||id>4||!unpackNick(b,n)||n.empty()||!validNick(n,roomCode,false)){drop(c);return;}auto& v=slot(id);v.id=id;v.nickname=n;return;}
   if(b[3]==State&&self){RacePeer v;if(!decode(b,v)||v.id<1||v.id>4){drop(c);return;}v.nickname=slot(v.id).nickname;if(v.nickname.empty()){drop(c);return;}if(!v.online){if(skinCache[v.id-1])storeSkin(v.id,{});if(c.rx.id==v.id)c.rx={};}slot(v.id)=v;return;}
   if(b[3]==Start&&self&&!go){auto delay=get(b,8);if(delay>3500){drop(c);return;}epoch=Clock::now()+std::chrono::milliseconds(delay);go=true;return;}
   drop(c);
  }
 }
 bool connectEndpoint(const Endpoint& ep){
  family=ep.family;hostGlobal=ep.global;auto s=socket(ep.family,SOCK_STREAM,IPPROTO_TCP);
  if(s==invalid||!nonblock(s)){shut(s);err="Cannot create socket";return false;}
  int r=connect(s,reinterpret_cast<const sockaddr*>(&ep.addr),ep.len);
  if(r!=0&&!wouldBlock()){shut(s);err="Connection refused";return false;}
  noDelay(s);Conn c;c.fd=s;c.dialing=r!=0;if(!c.dialing)sendHello(c);conns.push_back(std::move(c));active=true;return true;
 }
 void io(Conn& c){
  if(c.fd==invalid)return;
  if(!c.id&&Clock::now()-c.created>std::chrono::seconds(5)){drop(c);return;}
  if(c.dialing&&Clock::now()-c.last>std::chrono::seconds(10)){drop(c);return;}
  if(c.dialing){fd_set w,e;FD_ZERO(&w);FD_ZERO(&e);FD_SET(c.fd,&w);FD_SET(c.fd,&e);timeval tv{};int n=select(int(c.fd)+1,nullptr,&w,&e,&tv);if(n<=0)return;int errCode=0;
#ifdef _WIN32
   int len=sizeof(errCode);
#else
   socklen_t len=sizeof(errCode);
#endif
   if(getsockopt(c.fd,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&errCode),&len)!=0||errCode){drop(c);return;}c.dialing=false;sendHello(c);}
  for(int i=0;i<32&&c.fd!=invalid;i++){
   if(c.rx.remaining){int n=recv(c.fd,reinterpret_cast<char*>(c.rx.data.data()+c.rx.received),int(c.rx.remaining),0);if(n>0){c.rx.received+=size_t(n);c.rx.remaining-=size_t(n);c.last=Clock::now();continue;}if(n==0||!wouldBlock())drop(c);break;}
   int n=recv(c.fd,reinterpret_cast<char*>(c.input.data()+c.pos),int(N-c.pos),0);if(n>0){c.pos+=size_t(n);c.last=Clock::now();if(c.pos==N){handle(c,c.input);c.pos=0;}}else{if(n==0||!wouldBlock())drop(c);break;}}
  for(int i=0;i<32&&c.fd!=invalid;i++){
   if(!c.bulk.empty()){
    int n=send(c.fd,reinterpret_cast<const char*>(c.bulk.data()+c.bulkPos),int(c.bulk.size()-c.bulkPos),MSG_NOSIGNAL);
    if(n>0){c.bulkPos+=size_t(n);if(c.bulkPos==c.bulk.size()){c.bulk.clear();c.bulkPos=0;}continue;}if(!wouldBlock())drop(c);break;
   }
   if(!c.out.empty()){auto& b=c.out.front();int n=send(c.fd,reinterpret_cast<const char*>(b.data()+c.sent),int(N-c.sent),MSG_NOSIGNAL);if(n>0){c.sent+=size_t(n);if(c.sent==N){c.out.pop_front();c.sent=0;}continue;}if(!wouldBlock())drop(c);break;}
   if(!nextSkin(c))break;
  }
  if(c.rx.id&&Clock::now()-c.rx.started>std::chrono::seconds(60))drop(c);

  if(c.closing&&c.out.empty()){drop(c);return;}
  if(c.fd!=invalid&&Clock::now()-c.last>std::chrono::seconds(15))drop(c);
 }
};
RaceNet::RaceNet():p(new Impl){static const int status=initSockets();if(status)p->err="Socket initialization failed";}
RaceNet::~RaceNet(){close();}
void RaceNet::close(){p->closeAll();}
bool RaceNet::host(std::string a,uint16_t port,std::string code,std::string nickname){close();p->err.clear();if(!validNick(nickname,code)){p->err="Invalid nickname (1-12 ASCII letters, digits, spaces, _ or -; not room code)";return false;}p->localNick=nickname;Endpoint ep;if(!endpoint(a,ep,port)){p->err="Use explicit private/localhost IPv4 or unicast IPv6 (link-local needs numeric %scope)";return false;}if(!validCode(code,ep.global)){p->err="Room code must be 8–20 ASCII alphanumeric for global IPv6";return false;}p->roomCode=code;p->family=ep.family;p->hostGlobal=ep.global;auto s=socket(ep.family,SOCK_STREAM,IPPROTO_TCP);int one=1;if(s!=invalid&&ep.family==AF_INET6&&setsockopt(s,IPPROTO_IPV6,IPV6_V6ONLY,reinterpret_cast<const char*>(&one),sizeof(one))!=0){shut(s);p->err="Cannot configure IPv6-only socket";return false;}if(s==invalid||!nonblock(s)||bind(s,reinterpret_cast<sockaddr*>(&ep.addr),ep.len)||listen(s,4)){shut(s);p->err="Cannot bind/listen (address or port unavailable)";return false;}p->listener=s;p->isHost=p->active=true;p->self=1;p->slot(1)={1,{},true,0,p->chooseNick(1,nickname)};return true;}
bool RaceNet::join(std::string a,uint16_t port,std::string code,std::string nickname){
 close();p->err.clear();if(!validNick(nickname,code)){p->err="Invalid nickname (1-12 ASCII letters, digits, spaces, _ or -; not room code)";return false;}p->localNick=nickname;Endpoint ep;
 if(endpoint(a,ep,port,true)){if(!validCode(code,ep.global)){p->err="Room code must be 8-20 ASCII alphanumeric for public addresses";return false;}p->roomCode=code;return p->connectEndpoint(ep);}
 if(!port||!validHostname(a)){p->err="Use a unicast IP literal or DNS hostname (port separately)";return false;}
 if(!validCode(code,true)){p->err="DNS joins require an 8-20 ASCII alphanumeric room code";return false;}
 p->dns=resolveAsync(a,port);if(!p->dns){p->err="DNS resolver busy; retry later";return false;}
 p->roomCode=code;p->dnsDeadline=Clock::now()+std::chrono::seconds(8);p->active=true;return true;
}
void RaceNet::poll(){if(!p->active)return;auto now=Clock::now();
 if(p->dns){if(p->dns->done.load(std::memory_order_acquire)){auto endpoints=std::move(p->dns->results);p->dns.reset();bool ok=false;for(const auto& ep:endpoints)if(p->connectEndpoint(ep)){ok=true;p->err.clear();break;}if(!ok){p->active=false;p->err="DNS returned no reachable permitted endpoint";}}else if(now>p->dnsDeadline){p->dns.reset();p->active=false;p->err="DNS resolution timed out";}if(!p->active||p->dns)return;}

 if(p->isHost){for(int i=0;i<4;i++){sockaddr_storage remote{};
#ifdef _WIN32
 int addrLen=sizeof(remote);
#else
 socklen_t addrLen=sizeof(remote);
#endif
 Sock s=accept(p->listener,reinterpret_cast<sockaddr*>(&remote),&addrLen);if(s==invalid)break;if(p->go||p->conns.size()>=3||!allowedRemote(remote,p->family,p->hostGlobal)||!nonblock(s)){shut(s);continue;}noDelay(s);Conn c;c.fd=s;p->conns.push_back(std::move(c));}}
 for(auto& c:p->conns)p->io(c);
 for(auto& c:p->conns)if(c.fd==invalid){if(p->isHost&&c.id){auto& v=p->slot(c.id);v.online=false;v.state.visible=false;p->storeSkin(c.id,{});p->broadcast(encode(State,v));}else if(!p->isHost){p->active=false;p->clearRemoteSkins();if(p->err.empty())p->err=p->self?"Disconnected from host":"Room refused or incompatible version (requires skin-sharing v4 build); check code";for(auto& v:p->roster){v.online=false;v.state.visible=false;}}}
 p->conns.erase(std::remove_if(p->conns.begin(),p->conns.end(),[](const Conn&c){return c.fd==invalid;}),p->conns.end());
 if(p->active&&p->self&&(p->dirty||now-p->lastHeartbeat>std::chrono::seconds(1))&&(now-p->lastPublish>std::chrono::milliseconds(32))){
 p->lastPublish=p->lastHeartbeat=now;p->dirty=false;if(p->isHost){p->setLocal(p->local);for(auto& v:p->roster)if(v.id)p->broadcast(encode(State,v));}else{RacePeer q{p->self,p->local,true,0,{}};if(!p->go||countdownMs()>0||q.state.floor!=100)q.state.finished=false;queue(p->conns.front(),encode(Snapshot,q));}}
}
bool RaceNet::setLocalSkin(const std::vector<uint8_t>& b){if(!p->active||(!b.empty()&&!validSkin(b)))return false;Skin clean=b;if(!clean.empty())canonicalize(clean);Blob blob=b.empty()?Blob{}:std::make_shared<const Skin>(std::move(clean));p->localSkin=blob;if(p->self)p->storeSkin(p->self,blob,blob?crc32(*blob):0);return true;}
const std::vector<uint8_t>* RaceNet::remoteSkin(uint32_t id)const{if(id<1||id>4||id==p->self||!p->skinCache[id-1])return nullptr;return p->skinCache[id-1].get();}
uint64_t RaceNet::skinRevision(uint32_t id)const{return id<1||id>4?0:p->skinRev[id-1];}
void RaceNet::publish(const RaceSnapshot&s){if(valid(s)){if(!p->local.finished||!p->go)p->local=s;p->dirty=true;}}
bool RaceNet::start(){if(!p->isHost||p->go||!p->active)return false;unsigned cnt=0;for(auto&v:p->roster)cnt+=v.online;if(cnt<2)return false;p->go=true;p->epoch=Clock::now()+std::chrono::milliseconds(3000);auto b=msg(Start);put(b,8,3000);p->broadcast(b);return true;}
bool RaceNet::started()const{return p->go&&countdownMs()==0;}
int RaceNet::countdownMs()const{if(!p->go)return -1;return int(std::max<int64_t>(0,std::chrono::duration_cast<std::chrono::milliseconds>(p->epoch-Clock::now()).count()));}
uint32_t RaceNet::elapsedMs()const{return p->elapsed();}
uint32_t RaceNet::localId()const{return p->self;}
std::vector<RacePeer> RaceNet::peers()const{std::vector<RacePeer> v;for(auto x:p->roster)if(x.id){if(!x.state.finished)x.elapsedMs=p->elapsed();v.push_back(x);}std::sort(v.begin(),v.end(),[](const RacePeer&a,const RacePeer&b){if(a.state.finished!=b.state.finished)return a.state.finished;if(a.online!=b.online&&!a.state.finished)return a.online;if(a.state.finished){if(a.elapsedMs!=b.elapsedMs)return a.elapsedMs<b.elapsedMs;}else {if(a.state.floor!=b.state.floor)return a.state.floor>b.state.floor;if(a.state.progress!=b.state.progress)return a.state.progress>b.state.progress;}return a.id<b.id;});return v;}
bool RaceNet::connected()const{return p->active&&(p->isHost||p->self!=0);}
std::string RaceNet::error()const{return p->err;}
}
