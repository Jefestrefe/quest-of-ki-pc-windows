#include "local_skin.hpp"
static ki::LocalSkin localSkin;
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <dbt.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
#include <stdexcept>
#include "core.hpp"
#include "maps.h"
#include "retrographics.h"
#include "progression.hpp"
#ifdef near
#undef near
#endif
#include "enemies.hpp"
#include "audio.hpp"

#include "game.hpp"
#include "presentation.hpp"
#include "xinput_windows.hpp"
#include "directinput_windows.hpp"
#include "pacing_windows.hpp"
#include "race.hpp"
#include "race_endpoint.hpp"
#include "reward_notice.hpp"
#include "death_diagnostic.hpp"
#include "multiplayer_menu.hpp"
#include "nes_menu_font.hpp"
#include "spanish_script.hpp"
#include "english_script.hpp"
#include "ui_language.hpp"
#include "tower_hud.hpp"
#include "profile_store.hpp"
#include "quox_clip.hpp"
#include "rom_picker.hpp"
#include <set>
#include "race_play.hpp"
#include "race_hud.hpp"

namespace {
constexpr int BaseW=256,WideW=426,H=240;
int W=BaseW;bool widePreview=false;bool legacyLayoutQa=false;
int renderShift(){return (W-BaseW)/2;}
HWND wnd=nullptr;
ki::RomData* rom=nullptr;
std::unique_ptr<ki::RetroGraphics> gfx;
std::unique_ptr<ki::Game> game;
ki::AudioSequencer audio;
ki::DeathDiagnostic deathDiagnostic;
ki::RewardNotice rewardNotice;bool rewardText=true;
bool running=true,paused=false,audioReady=false,debugWing=false;
ki::Presentation presentation;
int warpInitialTicks=0,warpRevealAge=0,warpReveal=0;bool warpTextComplete=false;
int campaignPage=0,campaignPageTick=0,campaignHold=0,campaignClock=0,introHold=0,introReveal=0,bonusPage=0,bonusTick=0;
int presentationClock=0,openingPhase=0,attractPage=0,attractPageTick=0,attractClock=0,attractHold=0,campaignCinematicTick=0,campaignPreludeMarkers=0;

std::vector<uint32_t> pixels(BaseW*H);
bool raceMode=false,raceHost=false,raceAbort=false,raceEnter=false,raceRomValid=false;
enum class ShellPage {None,Home,Options,Multiplayer,Pause,PauseConfirm,RaceLeave,Profiles,ProfileActions,ProfileOverwrite};
bool pauseOptions=false;int activeProfile=0,selectedProfile=1;std::filesystem::path profilesRoot;
ShellPage shellPage=ShellPage::None;int shellIndex=0;bool spanishText=false;
bool internalQa=false;bool quoxQaDrive=false;
struct ReleaseHudState{
 enum FloorStatus:uint8_t { Future=0,Visited=1,Cleared=2,Skipped=3 };
 unsigned deaths=0;bool bonusUnlocked=false;unsigned revealTicks=0;
 std::array<uint8_t,101> floors{};int warpFrom=0,warpTo=0;
 void reset(){deaths=0;bonusUnlocked=false;revealTicks=0;floors.fill(Future);warpFrom=warpTo=0;}
 void visit(int f){if(f>=1&&f<=100&&floors[f]!=Cleared)floors[f]=Visited;}
 void clear(int f){if(f>=1&&f<=100)floors[f]=Cleared;}
 void observe(const ki::Game& g){
  for(const auto&e:g.events()){
   using E=ki::ProgressEventType;
   if(e.type==E::PlayerDied)++deaths;
   else if(e.type==E::RegularClear||e.type==E::CampaignCleared||e.type==E::BonusCleared)clear(e.value);
   else if(e.type==E::WarpStarted){warpFrom=e.value;warpTo=e.detail;visit(warpFrom);}
   else if(e.type==E::FloorStarted){
    if(warpFrom>0&&warpTo==e.value){for(int f=warpFrom+1;f<warpTo&&f<=100;++f)if(floors[f]==Future)floors[f]=Skipped;warpFrom=warpTo=0;}
    visit(e.value);
   }
  }
  if(g.state().stage==ki::ProgressStage::Playing)visit(g.state().floor);
  // Only local progression can reveal bonus section after campaign completion.
  if(g.state().floor>=61&&g.state().stage!=ki::ProgressStage::CampaignInterlude)bonusUnlocked=true;
 }
 void tick(){if(bonusUnlocked&&revealTicks<180)++revealTicks;}
 void resumeBonus(){bonusUnlocked=true;visit(61);}
 int visibleFloors() const{return bonusUnlocked?60+int(revealTicks*40/180):60;}
} hudState,soloHudBackup;
bool saveActiveProfile(bool reportFailure=true);
void showProfiles();
void startNewProfile();
void continueProfile();
ki_profile::Loaded profileLoad(int slot){return profilesRoot.empty()?ki_profile::Loaded{}:ki_profile::load(profilesRoot,slot);}
bool canContinueProfile(const ki_profile::Loaded& a){return a.payload&&a.payload->core.mode!=ki::GameCheckpointMode::Complete;}
ki_profile::Payload profilePayload(const ki::Game& g,const ReleaseHudState& h){
 ki_profile::Payload p;p.core=g.checkpoint();p.floors=h.floors;p.deaths=h.deaths;p.revealTicks=h.revealTicks;p.bonusUnlocked=h.bonusUnlocked;p.warpFrom=h.warpFrom;p.warpTo=h.warpTo;return p;
}
void restoreHud(const ki_profile::Payload& p){hudState.floors=p.floors;hudState.deaths=p.deaths;hudState.revealTicks=p.revealTicks;hudState.bonusUnlocked=p.bonusUnlocked;hudState.warpFrom=p.warpFrom;hudState.warpTo=p.warpTo;}
bool borderlessMaximized=true;
int resolutionIndex=2;
constexpr std::array<int,3> resolutionWidths{1280,1600,1920},resolutionHeights{720,900,1080};
std::filesystem::path displayPrefsPath;
void loadDisplayPrefs(const std::filesystem::path& file){displayPrefsPath=file;std::ifstream f(file);int mode=1,res=2;if(f>>mode>>res&&(mode==0||mode==1)&&res>=0&&res<3){borderlessMaximized=mode==1;resolutionIndex=res;}}
void saveDisplayPrefs(){
 if(internalQa||displayPrefsPath.empty())return;
 auto temp=displayPrefsPath;temp+=L".pending-"+std::to_wstring(GetCurrentProcessId());
 std::ofstream f(temp);if(!f)return;f<<(borderlessMaximized?1:0)<<" "<<resolutionIndex<<"\n";f.close();
 if(f)MoveFileExW(temp.c_str(),displayPrefsPath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
bool animatedCutscenes=false;std::filesystem::path cutscenePrefsPath;
void loadCutscenePrefs(const std::filesystem::path& file){cutscenePrefsPath=file;animatedCutscenes=false;std::ifstream f(file);std::string mode,extra;if(f>>mode&&!(f>>extra)&&(mode=="original"||mode=="animated"))animatedCutscenes=mode=="animated";}
void saveCutscenePrefs(){if(internalQa||cutscenePrefsPath.empty())return;std::string value=animatedCutscenes?"animated\n":"original\n";ki_profile::atomicBytes(cutscenePrefsPath,std::vector<uint8_t>(value.begin(),value.end()));}
std::filesystem::path languagePath;
void applyLanguage(ki::UiLanguage lang){ki::uiLanguage=lang;spanishText=lang==ki::UiLanguage::Spanish;}
void loadLanguage(const std::filesystem::path& file){
 languagePath=file;std::ifstream f(file);std::string code;f>>code;applyLanguage(code=="es"?ki::UiLanguage::Spanish:code=="ja"?ki::UiLanguage::Japanese:ki::UiLanguage::English);
}
void saveLanguage(){
 if(internalQa||languagePath.empty())return;
 auto temp=languagePath;temp+=L".pending-"+std::to_wstring(GetCurrentProcessId());
 std::ofstream f(temp);if(!f)return;f<<(ki::englishUi()?"en":spanishText?"es":"ja")<<"\n";f.close();
 if(f)MoveFileExW(temp.c_str(),languagePath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
std::wstring windowTitle(){return ki::englishUi()?L"The Quest of Ki - Definitive Edition":ki::japaneseUi()?L"カイのぼうけん - PC":L"Con todo el Ki - Edición definitiva";}
ki::MultiplayerMenu multiplayerMenu;
std::unique_ptr<ki::Game> soloBackup;ki::Presentation soloPresentation;

ki::RaceNet raceNet;
bool shareSkin=false;
std::array<ki::LocalSkin,5> remoteSkins{};
std::array<uint64_t,5> skinRevisions{};
void publishSkin(){if(shareSkin)raceNet.setLocalSkin(localSkin.canonicalBytes());else raceNet.setLocalSkin({});}
void refreshRemoteSkins(){for(unsigned id=1;id<remoteSkins.size();++id){auto r=raceNet.skinRevision(id);auto* bytes=raceNet.remoteSkin(id);if(!bytes||id==raceNet.localId()){remoteSkins[id]=ki::LocalSkin{};skinRevisions[id]=0;}else if(r!=skinRevisions[id]){remoteSkins[id].loadBytes(*bytes);skinRevisions[id]=r;}}}

ki::RacePlay racePlay;
std::array<ki::GhostTrack,5> ghosts{};
std::vector<ki::RacePeer> racePeers;
ki::RaceSnapshot raceLocal{};
uint32_t raceFinishedMs=0;
unsigned racePublishTick=0;
std::wstring raceEndpoint;
constexpr int RaceW=ki::RaceCanvasW,RaceH=ki::RaceCanvasH;
using RomDigest=std::array<uint8_t,32>;
std::optional<RomDigest> romDigest(const uint8_t* data,size_t size){
 BCRYPT_ALG_HANDLE alg=nullptr;if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return {};
 RomDigest out{};BCRYPT_HASH_HANDLE hash=nullptr;NTSTATUS result=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0);
 if(result>=0)result=BCryptHashData(hash,const_cast<PUCHAR>(data),static_cast<ULONG>(size),0);if(result>=0)result=BCryptFinishHash(hash,out.data(),static_cast<ULONG>(out.size()),0);if(hash)BCryptDestroyHash(hash);BCryptCloseAlgorithmProvider(alg,0);if(result<0)return {};return out;
}
const RomDigest exactRomDigest{{0x89,0x84,0xC0,0x45,0x36,0x77,0x70,0x2A,0x58,0x13,0x23,0xF8,0x48,0x05,0x0D,0xCC,0xCE,0xEF,0xE6,0x69,0x4E,0xDB,0xCE,0x87,0xA6,0x7C,0x34,0x52,0xED,0x56,0x3A,0xE6}};
const RomDigest payloadDigest{{0x67,0x12,0x3F,0xE2,0x8C,0xF5,0xFB,0xAD,0xEA,0xFC,0x77,0x40,0x0A,0x08,0x12,0xF0,0x13,0x5A,0xB3,0x67,0x06,0xEC,0x7D,0x12,0x67,0xF8,0x49,0x31,0xD0,0x44,0xE7,0x1D}};
bool sameRaceRom(const std::vector<uint8_t>& bytes){return romDigest(bytes.data(),bytes.size())==exactRomDigest;}
enum class RomKind{Exact,EquivalentHeader,WrongLayout,Unverified};
RomKind classifyRom(const std::vector<uint8_t>& b){
 if(b.size()!=196624||b[0]!='N'||b[1]!='E'||b[2]!='S'||b[3]!=0x1a||b[4]!=8||b[5]!=8||b[6]!=0x41||b[7]!=0||b[8]>1||b[9]!=0||b[10]!=0||b[11]!=0)return RomKind::WrongLayout;
 if(sameRaceRom(b))return RomKind::Exact;
 // Only equivalent header metadata is tolerated; never parse unknown PRG/CHR.
 return romDigest(b.data()+16,b.size()-16)==payloadDigest?RomKind::EquivalentHeader:RomKind::Unverified;
}
std::vector<uint8_t> canonicalHeader(std::vector<uint8_t> bytes){if(bytes.size()!=196624)throw std::runtime_error("unsupported ROM length");for(size_t i=8;i<16;i++)bytes.at(i)=0;return bytes;}
std::wstring digestHex(const RomDigest& d){const wchar_t* hex=L"0123456789abcdef";std::wstring s;for(auto c:d){s+=hex[c>>4];s+=hex[c&15];}return s;}
bool bootRomInMemory(const std::vector<uint8_t>& bytes){try{auto data=ki::RomData::fromBytes(canonicalHeader(bytes));ki::Game probe(data,1);ki::RetroGraphics graphics(data);if(probe.state().floor!=1)return false;for(auto screen:{graphics.bootLogo(),graphics.titleScreen(false)}){auto p=graphics.palette(screen.paletteIndex);volatile uint32_t value=0;for(int y=0;y<240;y++)for(int x=0;x<256;x++)value^=graphics.screenPixel(screen,p,x,y);(void)value;}return true;}catch(...){return false;}}
std::optional<ki_rom::Error> checkStartupRom(const std::filesystem::path& p,RomKind* detected=nullptr,RomDigest* identity=nullptr){
 std::error_code ec;if(!std::filesystem::is_regular_file(p,ec))return ki_rom::Error::Missing;
 std::ifstream input(p,std::ios::binary|std::ios::ate);if(!input)return ki_rom::Error::Missing;if(input.tellg()!=196624)return ki_rom::Error::Invalid;
 input.seekg(0);std::vector<uint8_t> bytes(196624);if(!input.read(reinterpret_cast<char*>(bytes.data()),bytes.size()))return ki_rom::Error::Missing;
 auto kind=classifyRom(bytes);if(detected)*detected=kind;if(kind==RomKind::WrongLayout)return ki_rom::Error::Invalid;if(kind==RomKind::Unverified)return ki_rom::Error::Unverified;
 auto digest=romDigest(bytes.data(),bytes.size());if(!digest||!bootRomInMemory(bytes))return ki_rom::Error::Boot;if(identity)*identity=*digest;return {};
}
constexpr std::array<uint32_t,5> ghostTints{{0,0xFF70D8FFu,0xFFF9A1D0u,0xFFE5D46Bu,0xFF79F3ADu}};
std::wstring raceTime(uint32_t ms){
 auto min=ms/60000,sec=(ms/1000)%60,tenth=(ms/100)%10;
 return std::to_wstring(min)+L":"+(sec<10?L"0":L"")+std::to_wstring(sec)+L"."+std::to_wstring(tenth);
}
std::wstring raceName(uint32_t id){
 auto it=std::find_if(racePeers.begin(),racePeers.end(),[&](auto&r){return r.id==id;});
 std::string nick=it!=racePeers.end()?it->nickname:"";
 return nick.empty()||nick=="Jugador "+std::to_string(id)?ki::uiText(L"Jugador ")+std::to_wstring(id):std::wstring(nick.begin(),nick.end());
}

uint8_t walkAccumulator=0;int renderedPose=0;

// Compose the whole client area off-screen, then publish in one BitBlt. Never
// erase/fill a visible window DC before painting its replacement frame.
class DibSurface {
 HDC dc_=nullptr; HBITMAP bitmap_=nullptr; HGDIOBJ original_=nullptr;
 void* data_=nullptr; int width_=0,height_=0;
 public:
 ~DibSurface(){release();}
 DibSurface()=default; DibSurface(const DibSurface&)=delete; DibSurface& operator=(const DibSurface&)=delete;
 void release(){
  if(dc_&&original_)SelectObject(dc_,original_);
  if(bitmap_)DeleteObject(bitmap_);
  if(dc_)DeleteDC(dc_);
  dc_=nullptr;bitmap_=nullptr;original_=nullptr;data_=nullptr;width_=height_=0;
 }
 bool ensure(int w,int h){
  if(w<=0||h<=0)return false;
  if(dc_&&w==width_&&h==height_)return true;
  HDC dc=CreateCompatibleDC(nullptr);if(!dc)return false;
  BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;
  bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
  void* data=nullptr;HBITMAP bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&data,nullptr,0);
  if(!bmp||!data){if(bmp)DeleteObject(bmp);DeleteDC(dc);return false;}
  HGDIOBJ original=SelectObject(dc,bmp);
  if(!original||original==HGDI_ERROR){DeleteObject(bmp);DeleteDC(dc);return false;}
  release();dc_=dc;bitmap_=bmp;original_=original;data_=data;width_=w;height_=h;return true;
 }
 HDC dc()const{return dc_;}
 const uint32_t* data()const{return static_cast<const uint32_t*>(data_);}
 uint32_t* mutableData(){return static_cast<uint32_t*>(data_);}
 int width()const{return width_;}
 int height()const{return height_;}
};
DibSurface nativeFrame,clientFrame,racePanel,towerFrame;
QuoxClip quoxClip(216),ishtarClip(240);std::filesystem::path quoxPath,ishtarPath;
ki::XInputPad xbox;
ki::PadMapper padMapper;
ki::PadInput padState;
ki::DirectInputPad directPad;
ki::RawPad genericRaw;
ki::Profiles profiles;
ki::RemapSession remap;
bool remapActive=false,preferGeneric=false;
std::uint32_t remapProduct=0;
std::filesystem::path profilesPath;
std::wstring controlNotice;
int noticeTicks=0;



class WaveOutput {
 HWAVEOUT handle_=nullptr;
 struct Block { std::array<std::int16_t,800> pcm{}; WAVEHDR hdr{}; bool prepared=false;};
 std::array<Block,8> blocks_{};
 double remainder_=0;
 public:
 ~WaveOutput(){close();}
 bool open(){
  WAVEFORMATEX fmt{};fmt.wFormatTag=WAVE_FORMAT_PCM;fmt.nChannels=1;fmt.nSamplesPerSec=48000;fmt.wBitsPerSample=16;fmt.nBlockAlign=2;fmt.nAvgBytesPerSec=96000;
  return waveOutOpen(&handle_,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL)==MMSYSERR_NOERROR;
 }
 void submit(ki::AudioSequencer& synth,bool pause){
  if(!handle_)return;
  remainder_+=48000.0/ki::TickHz;
  unsigned n=static_cast<unsigned>(remainder_);remainder_-=n;
  std::array<float,800> sample{};synth.tick(pause);synth.render(sample.data(),n,48000);
  for(auto& b:blocks_){
   if(b.prepared){
    if(!(b.hdr.dwFlags&WHDR_DONE))continue;
    if(waveOutUnprepareHeader(handle_,&b.hdr,sizeof b.hdr)!=MMSYSERR_NOERROR)continue;
    b.prepared=false;
   }
   for(unsigned i=0;i<n;++i)b.pcm[i]=static_cast<std::int16_t>(std::clamp(sample[i],-1.0f,1.0f)*6000.0f);
   b.hdr={};b.hdr.lpData=reinterpret_cast<LPSTR>(b.pcm.data());b.hdr.dwBufferLength=n*sizeof(std::int16_t);
   if(waveOutPrepareHeader(handle_,&b.hdr,sizeof b.hdr)!=MMSYSERR_NOERROR)return;
   b.prepared=true;
   if(waveOutWrite(handle_,&b.hdr,sizeof b.hdr)!=MMSYSERR_NOERROR){
     waveOutUnprepareHeader(handle_,&b.hdr,sizeof b.hdr);b.prepared=false;
   }
   return;
  }
 }
 void close(){
  if(!handle_)return;
  waveOutReset(handle_);
  for(auto& b:blocks_)if(b.prepared)waveOutUnprepareHeader(handle_,&b.hdr,sizeof b.hdr);
  waveOutClose(handle_);handle_=nullptr;
 }
} wave;
bool down(int key){return (GetAsyncKeyState(key)&0x8000)!=0;}
void startMusic(){if(audioReady){audio.play_sfx(1,7);audio.play_music(game->map().floorNumber==60?4:game->map().timeLimit>=60?8:3);}}
void titleMusic(){if(audioReady)audio.stop();}
void resetGame(int n){rewardNotice.clear();game->reset(std::clamp(n,1,100));debugWing=false;paused=false;walkAccumulator=0;renderedPose=0;presentation.retryPending=false;presentation.stageCard(false);if(audioReady)audio.stop();}
void command(ki::PresentationCommand cmd){
 using C=ki::PresentationCommand;
 switch(cmd){
  case C::NewGame:hudState.reset();resetGame(1);hudState.visit(1);openingPhase=presentationClock&255;presentation.enter(ki::ScreenPhase::Opening);break;
  case C::ContinueGame:rewardNotice.clear();if(game->continueGame()){hudState.observe(*game);saveActiveProfile();}presentation.enter(ki::ScreenPhase::Active);if(audioReady)audio.stop();break;
  case C::ContinueBonus:hudState.resumeBonus();resetGame(61);saveActiveProfile();break;
  case C::RetryGame:rewardNotice.clear();if(game->retry()){hudState.observe(*game);saveActiveProfile();}break;
  case C::ReturnTitle:paused=false;saveActiveProfile();titleMusic();break;
  default:break;
 }
}
void notice(const std::wstring& message){controlNotice=message;noticeTicks=150;}
bool saveActiveProfile(bool reportFailure){
 if(raceMode||activeProfile==0)return true;
 bool ok=!profilesRoot.empty()&&ki_profile::save(profilesRoot,activeProfile,profilePayload(*game,hudState));
 if(!ok&&reportFailure)notice(L"NO SE PUDO GUARDAR");return ok;
}
void autoSaveSoloBoundary(){
 if(raceMode||!activeProfile)return;
 using E=ki::ProgressEventType;
 for(auto&e:game->events())if(e.type==E::FloorRequested||e.type==E::FloorStarted||e.type==E::PlayerDied||e.type==E::CampaignCleared||e.type==E::BonusCleared){saveActiveProfile();return;}
}
ki::GenericProfile profileFor(std::uint32_t product){
 auto it=profiles.find(product);return it==profiles.end()?ki::defaultProfile(product):it->second;
}
void loadBindings(const std::filesystem::path& exe){
 auto dir=exe.parent_path();
 for(int i=0;i<6;++i){
  if(std::filesystem::is_regular_file(dir/L"CMakeLists.txt")&&std::filesystem::is_directory(dir/L"src")){
   profilesPath=dir/L"controller_profiles.txt";break;
  }
  auto parent=dir.parent_path();if(parent==dir)break;dir=parent;
 }
 if(profilesPath.empty())profilesPath=exe.parent_path()/L"controller_profiles.txt";
 std::ifstream f(profilesPath);
 if(f&&!ki::loadProfiles(f,profiles))notice(L"Perfil ilegible: usando valores base");
}
bool saveBindings(){
 if(profilesPath.empty())return false;
 auto temp=profilesPath;temp+=L".pending-"+std::to_wstring(GetCurrentProcessId());
 std::error_code ec;if(std::filesystem::exists(temp,ec)||ec)return false;
 std::ofstream f(temp);if(!f)return false;ki::writeProfiles(f,profiles);f.close();if(!f)return false;
 return MoveFileExW(temp.c_str(),profilesPath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
}
void finishRemap(){
 if(!ki::validProfile(remap.profile)){notice(L"Perfil no guardado: datos invalidos");remapActive=false;return;}
 profiles[remapProduct]=remap.profile;
 remapActive=false;preferGeneric=true;padMapper.reset();padState={};
 notice(saveBindings()?L"Mando configurado y guardado":L"Perfil activo, no se pudo guardar");
}
void startRemap(){
 if(!genericRaw.connected){preferGeneric=true;directPad.requestScan();notice(L"Buscando DirectInput; pulsa F4 otra vez si se conecta");return;}
 remapProduct=genericRaw.product;remap.begin(profileFor(remapProduct));remapActive=true;padMapper.reset();padState={};
}
void resizeMode(){
 if(!wnd)return;
 if(legacyLayoutQa)return;
 HMONITOR monitor=MonitorFromWindow(wnd,MONITOR_DEFAULTTONEAREST);MONITORINFO mi{};mi.cbSize=sizeof(mi);
 if(!GetMonitorInfoW(monitor,&mi))return;
 auto area=mi.rcWork;int availW=area.right-area.left,availH=area.bottom-area.top;
 if(borderlessMaximized){
  SetWindowLongPtrW(wnd,GWL_STYLE,WS_POPUP|WS_VISIBLE);
  SetWindowPos(wnd,nullptr,area.left,area.top,availW,availH,SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
 }else{
  SetWindowLongPtrW(wnd,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);
  int targetW=resolutionWidths[resolutionIndex],targetH=resolutionHeights[resolutionIndex];
  RECT r{0,0,targetW,targetH};AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);
  int ww=std::min(availW,int(r.right-r.left)),hh=std::min(availH,int(r.bottom-r.top));
  SetWindowPos(wnd,nullptr,area.left+(availW-ww)/2,area.top+(availH-hh)/2,ww,hh,SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
 }
}
void clearRaceState(){
 raceNet.close();racePlay=ki::RacePlay{};racePeers.clear();ghosts={};raceLocal={};remoteSkins={};skinRevisions={};
 raceFinishedMs=0;racePublishTick=0;raceAbort=raceEnter=false;rewardNotice.clear();
}
void homeMenu(){pauseOptions=false;shellPage=ShellPage::Home;shellIndex=0;multiplayerMenu.close();}
void openPauseMenu(){
 if(raceMode||presentation.phase!=ki::ScreenPhase::Active||game->state().stage!=ki::ProgressStage::Playing)return;
 pauseOptions=false;shellPage=ShellPage::Pause;shellIndex=0;
 if(!paused){paused=true;if(audioReady)audio.play_sfx(0,8);}
}
void resumePause(){
 shellPage=ShellPage::None;shellIndex=0;pauseOptions=false;
 if(paused){paused=false;if(audioReady)audio.play_sfx(0,8);}
}
void abandonSoloRun(){if(!saveActiveProfile())return;paused=false;pauseOptions=false;rewardNotice.clear();presentation.showTitle(false);titleMusic();homeMenu();}
void showProfiles(){shellPage=ShellPage::Profiles;shellIndex=std::clamp(selectedProfile-1,0,2);pauseOptions=false;}
void startNewProfile(){
 auto next=std::make_unique<ki::Game>(*rom,1);ReleaseHudState h;h.reset();h.visit(1);
 if(profilesRoot.empty()||!ki_profile::save(profilesRoot,selectedProfile,profilePayload(*next,h))){notice(L"NO SE PUDO GUARDAR");return;}
 activeProfile=selectedProfile;game=std::move(next);hudState=h;paused=false;rewardNotice.clear();walkAccumulator=0;renderedPose=0;
 shellPage=ShellPage::None;presentation.showTitle(false);openingPhase=presentationClock&255;presentation.enter(ki::ScreenPhase::Opening);if(audioReady)audio.stop();
}
void continueProfile(){
 auto loaded=profileLoad(selectedProfile);if(!canContinueProfile(loaded)){notice(L"NO SE PUDO CARGAR");return;}
 auto next=std::make_unique<ki::Game>(*rom,1);
 if(!next->restoreCheckpoint(loaded.payload->core)){notice(L"NO SE PUDO CARGAR");return;}
 activeProfile=selectedProfile;game=std::move(next);restoreHud(*loaded.payload);hudState.observe(*game);
 shellPage=ShellPage::None;paused=false;rewardNotice.clear();walkAccumulator=0;renderedPose=0;presentation.retryPending=false;
 if(audioReady)audio.stop();using M=ki::GameCheckpointMode;auto mode=loaded.payload->core.mode;
 if(mode==M::GameOver){game->continueGame();hudState.observe(*game);presentation.enter(ki::ScreenPhase::Active);saveActiveProfile();}
 else if(mode==M::CampaignInterlude){campaignPage=-1;campaignPageTick=campaignHold=campaignClock=campaignCinematicTick=campaignPreludeMarkers=0;presentation.enter(ki::ScreenPhase::Campaign);}
 else if(mode==M::BonusEnding){bonusPage=bonusTick=0;presentation.enter(ki::ScreenPhase::Bonus);if(audioReady){audio.clear_music_marker();audio.play_music(7);}}
 else {presentation.stageCard(mode==M::Retry);saveActiveProfile();}
 if(loaded.status==ki_profile::Status::Recovered)notice(L"COPIA RECUPERADA");
}
void returnFromOptions(){if(pauseOptions){shellPage=ShellPage::Pause;shellIndex=1;pauseOptions=false;}else homeMenu();}
void openMultiplayer(){shellPage=ShellPage::Multiplayer;shellIndex=0;multiplayerMenu.open();}
void returnToMultiplayer(){
 clearRaceState();raceMode=false;raceHost=false;paused=false;
 // Race state never becomes a solo Continue checkpoint.
 if(soloBackup){game=std::move(soloBackup);hudState=soloHudBackup;presentation=soloPresentation;presentation.enter(ki::ScreenPhase::Title);}else presentation.showTitle(false);titleMusic();openMultiplayer();resizeMode();
}
void handleKey(WPARAM wp);
void processRoomRequest(){
 auto request=multiplayerMenu.takeRequest();if(!request)return;
 if(!raceRomValid){multiplayerMenu.fail("La carrera requiere la ROM japonesa exacta.");std::fill(request->code.begin(),request->code.end(),char(0));return;}
 clearRaceState();
 bool host=request->host;bool ok=host?raceNet.host(request->address,request->port,request->code,request->nickname):raceNet.join(request->address,request->port,request->code,request->nickname);
 std::fill(request->code.begin(),request->code.end(),char(0));request->code.clear();
 if(!ok){multiplayerMenu.fail(raceNet.error());raceNet.close();return;}publishSkin();
 soloBackup=std::move(game);soloPresentation=presentation;soloHudBackup=hudState;hudState.reset();game=std::make_unique<ki::Game>(*rom,1);
 raceHost=host;raceMode=true;raceEndpoint=(host?L"Puerto local ":L"Puerto TCP ")+std::to_wstring(request->port);
 multiplayerMenu.close();shellPage=ShellPage::None;paused=false;
 presentation.enter(ki::ScreenPhase::Active);if(audioReady)audio.stop();resizeMode();
}
bool shellKey(WPARAM wp){
 if(shellPage==ShellPage::None)return false;
 if(shellPage==ShellPage::Profiles||shellPage==ShellPage::ProfileActions||shellPage==ShellPage::ProfileOverwrite){
  int count=shellPage==ShellPage::Profiles?4:shellPage==ShellPage::ProfileActions?3:2;
  if(wp==VK_UP)shellIndex=(shellIndex+count-1)%count;
  else if(wp==VK_DOWN||wp==VK_TAB)shellIndex=(shellIndex+1)%count;
  else if(wp==VK_ESCAPE){
   if(shellPage==ShellPage::Profiles)homeMenu();
   else if(shellPage==ShellPage::ProfileActions)showProfiles();
   else {shellPage=ShellPage::ProfileActions;shellIndex=1;}
  }else if(wp==VK_RETURN){
   if(shellPage==ShellPage::Profiles){
    if(shellIndex==3)homeMenu();else{selectedProfile=shellIndex+1;auto a=profileLoad(selectedProfile);shellPage=ShellPage::ProfileActions;shellIndex=canContinueProfile(a)?0:a.status==ki_profile::Status::Empty?1:2;}
   }else if(shellPage==ShellPage::ProfileActions){
    if(shellIndex==0){if(canContinueProfile(profileLoad(selectedProfile)))continueProfile();}
    else if(shellIndex==1){if(profileLoad(selectedProfile).status==ki_profile::Status::Empty)startNewProfile();else{shellPage=ShellPage::ProfileOverwrite;shellIndex=0;}}
    else showProfiles();
   }else{
    if(shellIndex==0){shellPage=ShellPage::ProfileActions;shellIndex=1;}else startNewProfile();
   }
  }return true;
 }
 if(shellPage==ShellPage::Pause||shellPage==ShellPage::PauseConfirm||shellPage==ShellPage::RaceLeave){
  int count=shellPage==ShellPage::Pause?3:2;
  if(wp==VK_UP)shellIndex=(shellIndex+count-1)%count;
  else if(wp==VK_DOWN)shellIndex=(shellIndex+1)%count;
  else if(wp==VK_ESCAPE||wp==VK_TAB){
   if(shellPage==ShellPage::Pause)resumePause();
   else if(shellPage==ShellPage::PauseConfirm){shellPage=ShellPage::Pause;shellIndex=2;}
   else {shellPage=ShellPage::None;shellIndex=0;}
  }else if(wp==VK_RETURN){
   if(shellPage==ShellPage::Pause){
    if(shellIndex==0)resumePause();
    else if(shellIndex==1){pauseOptions=true;shellPage=ShellPage::Options;shellIndex=0;}
    else{shellPage=ShellPage::PauseConfirm;shellIndex=0;}
   }else if(shellPage==ShellPage::PauseConfirm){
    if(shellIndex==0){shellPage=ShellPage::Pause;shellIndex=2;}else abandonSoloRun();
   }else{
    if(shellIndex==0){shellPage=ShellPage::None;shellIndex=0;}else returnToMultiplayer();
   }
  }return true;
 }
 if(shellPage==ShellPage::Multiplayer){
  if(wp==VK_UP)multiplayerMenu.up();else if(wp==VK_DOWN||wp==VK_TAB)multiplayerMenu.down();
  else if(wp==VK_LEFT)multiplayerMenu.left();else if(wp==VK_RIGHT)multiplayerMenu.right();
  else if(wp==VK_RETURN){multiplayerMenu.accept();processRoomRequest();}
  else if(wp==VK_ESCAPE)multiplayerMenu.back();
  else if(wp==VK_BACK)multiplayerMenu.erase();
  if(shellPage==ShellPage::Multiplayer&&!multiplayerMenu.active())homeMenu();return true;
 }
 int count=shellPage==ShellPage::Home?3:7;
 if(wp==VK_UP)shellIndex=(shellIndex+count-1)%count;
 else if(wp==VK_DOWN||wp==VK_TAB)shellIndex=(shellIndex+1)%count;
 else if(wp==VK_ESCAPE){if(shellPage==ShellPage::Options)returnFromOptions();else{shellPage=ShellPage::None;presentation.enter(ki::ScreenPhase::Title);}}
 else if(wp==VK_RETURN){
  if(shellPage==ShellPage::Home){
   if(shellIndex==0){showProfiles();}
   else if(shellIndex==1){shellPage=ShellPage::Options;shellIndex=0;}
   else openMultiplayer();
  }else{
   if(shellIndex==6)returnFromOptions();
   else if(shellIndex==5){animatedCutscenes=!animatedCutscenes;saveCutscenePrefs();}
   else if(shellIndex==4){resolutionIndex=(resolutionIndex+1)%3;saveDisplayPrefs();resizeMode();}
   else if(shellIndex==3){shareSkin=!shareSkin;}
   else if(shellIndex==1){borderlessMaximized=!borderlessMaximized;saveDisplayPrefs();resizeMode();}
   else if(shellIndex==2){applyLanguage(ki::nextLanguage(ki::uiLanguage));saveLanguage();if(wnd)SetWindowTextW(wnd,windowTitle().c_str());}
   else rewardText=!rewardText;
  }
 }return true;
}
void menuText(const std::string& text){
 if(shellPage==ShellPage::Multiplayer&&multiplayerMenu.textEditing())multiplayerMenu.text(text);
}
void handleKey(WPARAM wp){if(wp==VK_F9||(!internalQa&&(wp==VK_F1||wp==VK_F2||wp==VK_F3)))return;
 if(remapActive){
  if(wp==VK_ESCAPE){remapActive=false;padMapper.reset();notice(L"Configuracion cancelada");}
  else if(wp==VK_RETURN&&genericRaw.connected&&genericRaw.product==remapProduct){remap.skip(genericRaw);if(remap.complete())finishRemap();}
  return;
 }
 if(wp==VK_F10){borderlessMaximized=!borderlessMaximized;saveDisplayPrefs();resizeMode();return;}
 
 if(shellKey(wp))return;
 if(wp==VK_F8){rewardText=!rewardText;notice(rewardText?L"Texto premios activado":L"Texto premios desactivado");return;}
 if(wp==VK_F6||wp==VK_F7){notice(L"AUDIO NES ORIGINAL");return;}
 if(raceMode){
  if(wp=='R'&&(!raceNet.connected()||raceAbort)){returnToMultiplayer();return;}
  if(wp==VK_ESCAPE||wp==VK_TAB){if(racePlay.started()&&!raceAbort){shellPage=ShellPage::RaceLeave;shellIndex=0;}else if(wp==VK_ESCAPE)returnToMultiplayer();return;}
  if(wp==VK_RETURN){
   if(!racePlay.started()&&raceHost)raceNet.start();
   else if(racePlay.started())raceEnter=true;
   return;
  }
  // No debug floor jumps, wings or pausing in a timed race.
  if(wp==VK_F1||wp==VK_F2||wp==VK_F3||wp=='P'||wp==VK_TAB)return;
  if(wp==VK_F4&&racePlay.started())return;
  if(wp!=VK_F4&&wp!=VK_F5)return;
 }
 if(wp==VK_F4){startRemap();return;}
 if(wp==VK_F5){
  preferGeneric=!preferGeneric;padMapper.reset();padState={};if(preferGeneric&&!genericRaw.connected)directPad.requestScan();
  notice(preferGeneric?(genericRaw.connected?L"Entrada: mando DirectInput":L"DirectInput no conectado; respaldo Xbox/teclado"):L"Entrada: prioridad Xbox");
  return;
 }
 using P=ki::ScreenPhase;
 if(presentation.phase==P::BootLogo||presentation.phase==P::Opening)return;
 if(presentation.phase==P::AttractNotice||presentation.phase==P::AttractStory){
   if(wp==VK_RETURN||wp==VK_TAB){titleMusic();presentation.enter(P::Title);homeMenu();}return;
 }
 if(presentation.phase==P::Title){
   if(wp!=VK_F1&&wp!=VK_F2&&wp!=VK_F3)homeMenu();
   else if(wp==VK_F2)presentation.enter(P::Active);
 }else if(presentation.phase==P::TitleMenu){
   if(wp==VK_ESCAPE){homeMenu();return;}
   if(wp==VK_TAB||(wp==VK_UP&&presentation.continueSelected)||(wp==VK_DOWN&&!presentation.continueSelected))presentation.select();
   else if(wp==VK_RETURN)command(presentation.startPressed());
 }else if(wp==VK_RETURN){
   if(presentation.phase==P::Active&&game->state().stage==ki::ProgressStage::WarpPresentation){game->skipWarpPresentation();}
   else if(presentation.phase==P::Active){
   paused=!paused;if(audioReady)audio.play_sfx(0,8);
   }else if(presentation.phase==P::Intro){presentation.startPressed();startMusic();}
   else if(presentation.phase!=P::Campaign&&(presentation.phase!=P::Bonus||(bonusPage>=4&&bonusTick>=456)))command(presentation.startPressed());
 }else if(wp==VK_TAB&&presentation.phase==P::Active&&game->state().stage==ki::ProgressStage::WarpPresentation){game->skipWarpPresentation();}
 else if(wp==VK_TAB&&presentation.phase==P::Active&&game->state().stage==ki::ProgressStage::Playing){openPauseMenu();}
 else if(wp==VK_TAB&&presentation.phase==P::Intro){presentation.startPressed();startMusic();}
 else if(wp==VK_TAB&&(presentation.phase==P::GameOver||(presentation.phase==P::Bonus&&bonusPage>=4&&bonusTick>=456)))command(presentation.startPressed());
 else if(wp==VK_F1)resetGame(game->state().floor-1);
 else if(wp==VK_F2)resetGame(game->state().floor+1);
 else if(wp=='P'&&presentation.phase==P::Active){paused=!paused;if(audioReady)audio.play_sfx(0,8);}
 else if(wp==VK_F3){debugWing=!debugWing;game->setDebugWing(debugWing);}
}
void updateController(bool focused){
 directPad.setFocus(focused);
 if(!focused){padMapper.reset();padState={};genericRaw={};if(remapActive)remap.armed=false;return;}
 if(noticeTicks>0)--noticeTicks;
 auto xs=xbox.poll();
 // Do not enumerate HID/DirectInput in active Xbox frame path. Previously
 // every 120 ticks the duplicate Xbox was recreated on this same thread.
 const bool allowGenericScan=!xs.connected||preferGeneric||remapActive||presentation.phase!=ki::ScreenPhase::Active||paused;
 genericRaw=directPad.poll(allowGenericScan);
 if(remapActive){
  padState={};padMapper.reset();
  if(!genericRaw.connected){remap.armed=false;return;}
  if(genericRaw.product!=remapProduct){remapActive=false;notice(L"Mando cambiado: configuracion cancelada");return;}
  remap.update(genericRaw);if(remap.complete())finishRemap();return;
 }
 const auto sample=genericRaw.connected&&(preferGeneric||!xs.connected)?ki::mapGeneric(genericRaw,profileFor(genericRaw.product)):xs;
 padState=padMapper.update(sample);
 if(shellPage!=ShellPage::None){if(padState.backPressed)handleKey(VK_ESCAPE);else if(padState.upPressed)handleKey(VK_UP);else if(padState.downPressed)handleKey(VK_DOWN);else if(padState.startPressed||padState.aPressed)handleKey(VK_RETURN);return;}
 using P=ki::ScreenPhase;
 // Only rising edges generate UI actions. A remains the jump button in play.
 if(presentation.phase==P::Title){if(padState.anyPressed)handleKey(VK_RETURN);return;}
 if(presentation.phase==P::TitleMenu){
  if(padState.startPressed||padState.aPressed)handleKey(VK_RETURN);
  else if(padState.backPressed)handleKey(VK_TAB);
  else if(padState.upPressed)handleKey(VK_UP);
  else if(padState.downPressed)handleKey(VK_DOWN);
  return;
 }
 if(padState.startPressed)handleKey(VK_RETURN);
 else if(padState.backPressed)handleKey(raceMode?VK_ESCAPE:VK_TAB);
}
// Original dispatch E874 explicitly skips generic chest SFX for Wing and Life.
void treasureAudio(const ki::ProgressEvent& e){
 if(e.detail==static_cast<int>(ki::Treasure::Wing))audio.play_music(6);
 else if(e.detail!=static_cast<int>(ki::Treasure::Life))audio.play_sfx(0,3);
}
void lifeAudio(const ki::ProgressEvent& e,int& previousLives,bool& continued){
 if(e.type==ki::ProgressEventType::ContinueStarted)continued=true;
 if(e.type==ki::ProgressEventType::LifeChanged){
  if(!continued&&e.value>previousLives)audio.play_sfx(0,10);
  previousLives=e.value;
 }
}
void bumpAudio(int oldState,int state){
 if(!(oldState&0x70)&&(state&0x70))audio.play_sfx(1,(state&0x60)?2:1);
}
void raceAudioEvents(int oldState,int oldVY,int oldLives,bool oldGrounded){
 if(!audioReady)return;
 const auto&p=game->player();
 if((oldVY==0&&p.vy<0)||(!oldGrounded&&p.grounded&&!(p.state&0xf0)))audio.play_sfx(1,6);
 bumpAudio(oldState,p.state);
 if(!(oldState&0x80)&&(p.state&0x80))audio.play_sfx(1,3);
 bool continued=false;for(auto&e:game->events()){lifeAudio(e,oldLives,continued);
  if(e.type==ki::ProgressEventType::FloorStarted){walkAccumulator=0;renderedPose=0;audio.stop();startMusic();}
  else if(e.type==ki::ProgressEventType::KeyTaken)audio.play_sfx(0,2);
  else if(e.type==ki::ProgressEventType::TreasureOpened)treasureAudio(e);
  else if(e.type==ki::ProgressEventType::RegularClear||e.type==ki::ProgressEventType::CampaignCleared)audio.stop();
  else if(e.type==ki::ProgressEventType::WarpStarted){audio.stop();audio.play_music(5);}
  else if(e.type==ki::ProgressEventType::DoorOpened)audio.play_sfx(2,2);
  else if(e.type==ki::ProgressEventType::PlayerDied){audio.stop();audio.play_sfx(2,3);}
 }
}
void updateRaceSnapshot(){
 const auto&s=game->state();const auto&p=game->player();
 raceLocal.floor=uint16_t(s.floor);
 raceLocal.x=ki::pixel(p.x);raceLocal.y=ki::pixel(p.y);
 raceLocal.pose=uint8_t(std::clamp(renderedPose,0,21));
 raceLocal.facing=p.facing<0?0:1;
 raceLocal.lives=uint8_t(std::clamp(s.lives,0,99));
 raceLocal.time=uint16_t(std::clamp(s.remainingTime,0,999));
 raceLocal.progress=s.doorOpen?2:s.keyTaken?1:0;
 raceLocal.finished=racePlay.finished();
 raceLocal.visible=racePlay.started()&&!raceLocal.finished&&s.stage==ki::ProgressStage::Playing;
}
void simulateRace(){++presentationClock;hudState.tick();
 raceNet.poll();
 refreshRemoteSkins();racePeers=raceNet.peers();
 if(raceLocal.finished){auto it=std::find_if(racePeers.begin(),racePeers.end(),[](const auto&r){return r.id==raceNet.localId();});if(it!=racePeers.end()&&it->state.finished)raceFinishedMs=it->elapsedMs;}
 if((racePlay.started()||raceNet.countdownMs()>=0)&&!raceNet.connected())raceAbort=true;
 const bool focused=quoxQaDrive||GetForegroundWindow()==wnd;
 if(!quoxQaDrive)updateController(focused);
 if(!raceMode||raceAbort)return;
 if(!racePlay.started()&&raceNet.started()){
  racePlay.begin(*game);hudState.reset();hudState.visit(1);rewardNotice.clear();raceFinishedMs=0;racePublishTick=0;walkAccumulator=0;renderedPose=0;
  presentation.enter(ki::ScreenPhase::Active);
  if(audioReady){audio.stop();startMusic();}
 }
 if(audioReady)wave.submit(audio,!racePlay.started()||racePlay.finished());
 // The countdown is network-driven. No local simulation until the same start.
 if(racePlay.started()&&!racePlay.finished()){
  auto controls=focused&&!remapActive&&shellPage==ShellPage::None?ki::mergeControls(ki::Controls{down(VK_LEFT),down(VK_RIGHT),down('Z')||down(VK_SPACE),down('X')||down(VK_SHIFT)},padState.motion):ki::Controls{};
  int oldState=game->player().state,oldVY=game->player().vy,oldLives=game->state().lives;bool oldGrounded=game->player().grounded;
  if(racePlay.step(*game,controls,raceEnter)){hudState.observe(*game);
   rewardNotice.advance(game->events(),game->state().stage);if(internalQa)deathDiagnostic.observe(*game);
   const auto&p=game->player();renderedPose=gfx->selectPlayerPose(p.vx,p.vy,p.state,false,walkAccumulator);
   raceAudioEvents(oldState,oldVY,oldLives,oldGrounded);
  }
  raceEnter=false;
 }
 const bool wasFinished=raceLocal.finished;
 updateRaceSnapshot();
 if(raceLocal.finished&&!wasFinished){raceFinishedMs=raceNet.elapsedMs();if(audioReady)audio.stop();}
 if(++racePublishTick%3==0||(!wasFinished&&raceLocal.finished))raceNet.publish(raceLocal);
 for(unsigned id=1;id<ghosts.size();++id){
  auto it=std::find_if(racePeers.begin(),racePeers.end(),[&](const auto&r){return r.id==id;});
  if(it==racePeers.end()||id==raceNet.localId()||!it->online){ghosts[id].update(false,0,0,0,0);continue;}
  const auto&g=it->state;ghosts[id].update(g.visible&&!g.finished,g.floor,g.x,g.y,g.pose);
 }
}
void simulate(){
 if(!game)return;
 if(raceMode){simulateRace();return;}
 const bool focused=quoxQaDrive||GetForegroundWindow()==wnd;
 if(!quoxQaDrive)updateController(focused);
 if(shellPage!=ShellPage::None){if(audioReady)wave.submit(audio,true);return;}
 if(raceMode)return; // controller may have confirmed a room on this update
 const bool stop=paused||!focused||remapActive;
 if(audioReady)wave.submit(audio,stop);
 if(stop)return;
 ++presentationClock;hudState.tick();auto oldPhase=presentation.phase;
 const auto cmd=presentation.advance(game->state(),audioReady,audioReady&&audio.sfx_id(0)!=0);
 using P=ki::ScreenPhase;
 if(oldPhase==P::Title){
  if(presentation.age==204&&audioReady)audio.play_sfx(1,4);
  if(presentation.age>=1052){presentation.enter(P::AttractNotice);if(audioReady)audio.stop();}
 }
 if(oldPhase==P::AttractNotice&&presentation.age>=323){
  attractPage=attractPageTick=attractClock=attractHold=0;presentation.enter(P::AttractStory);
  if(audioReady){audio.stop();audio.clear_music_marker();audio.play_music(1);}
 }
 if(oldPhase==P::AttractStory){
  ++attractClock;++attractPageTick;
  static constexpr int marks[]={573,1321,2025,2795,3367,4115,4643,5347,6135,6902};
  if(attractPage<10){auto page=gfx->attractStoryPage(attractPage,std::max(0,attractPageTick-60)/4);
   if(page.complete&&((audioReady&&audio.consume_music_marker())||(!audioReady&&attractClock>=marks[attractPage]))){++attractPage;attractPageTick=attractPage==10?10000:0;}}
  else if(++attractHold>=96){presentation.enter(P::Title);titleMusic();}
 }
 if(oldPhase==P::Opening){
  if(presentation.age==2&&audioReady)audio.play_sfx(0,5);
  if(presentation.age>=373&&(!audioReady||audio.sfx_id(0)==0)){presentation.stageCard(false);if(audioReady)audio.stop();}
 }

 if(oldPhase==ki::ScreenPhase::StageCard&&presentation.phase==ki::ScreenPhase::Active){
  // B2BB skips if Start/Select held or pointer high zero. Retry path goes directly to room.
  if(!presentation.retryCard&&!down(VK_RETURN)&&!down(VK_TAB)&&!padState.startHeld&&!padState.backHeld&&gfx->interludeScreen(game->map().floorNumber,false,0).present){
   introHold=introReveal=0;presentation.enter(ki::ScreenPhase::Intro);if(audioReady)audio.play_music(4);
  }else startMusic();
 }
 if(oldPhase==ki::ScreenPhase::Intro){
  if(presentation.age>=60)++introReveal;
  auto message=gfx->interludeScreen(game->map().floorNumber,false,introReveal/5);
  if(message.complete&&++introHold>=120){presentation.enter(ki::ScreenPhase::Active);startMusic();}
 }
 if(oldPhase==ki::ScreenPhase::Death&&presentation.phase==ki::ScreenPhase::GameOver&&audioReady)audio.play_sfx(0,9);
 if(oldPhase==ki::ScreenPhase::Clear&&presentation.phase==ki::ScreenPhase::Bonus){
  bonusPage=bonusTick=0;if(audioReady){audio.stop();audio.clear_music_marker();audio.play_music(7);}
 }
 if(oldPhase==ki::ScreenPhase::Clear&&presentation.age==57&&audioReady)audio.play_sfx(0,6);
 if(oldPhase==P::Campaign){
  if(campaignPage<0){
   ++campaignCinematicTick;const int t=campaignCinematicTick;
   if(audioReady){
    if(t==24)audio.play_sfx(0,1);
    if(t==654)audio.play_sfx(0,4);
    if(t==1118||t==1142)audio.play_sfx(2,1);
    if(t==1223||t==1742)audio.play_sfx(1,5);
    if(t==1748){audio.clear_music_marker();audio.play_music(2);}
    if(t>=1748&&audio.consume_music_marker())++campaignPreludeMarkers; // two markers synchronise the prelude
   }
   if(t>=1748)++campaignClock;
   if(t>=3374&&(!audioReady||campaignPreludeMarkers>=2||audio.music_id()==0)){campaignPage=0;campaignPageTick=campaignHold=0;}
  }else{
   ++campaignPageTick;++campaignClock;
   static constexpr int markers[]={869,1625,2390,3155,3728,4493,5257,6022,6309,6596,6882,7169,7456,7742,8029,8316,8698,9081,9463,9845,10228,10459};
   if(campaignPage<5){auto page=gfx->campaignDialogue(campaignPage,std::max(0,campaignPageTick-17)/5);
    if(page.complete&&((audioReady&&audio.consume_music_marker())||(!audioReady&&campaignClock>=markers[campaignPage+2]))){++campaignPage;campaignPageTick=campaignHold=0;}}
   else if(campaignPage<18){if((audioReady&&audio.consume_music_marker())||(!audioReady&&campaignClock>=markers[campaignPage+2])){++campaignPage;campaignPageTick=0;}}
   else if((audioReady&&audio.music_id()==0&&++campaignHold>=64)||(!audioReady&&campaignClock>=10523)){++campaignPage;}
   if(campaignPage>=19){presentation.showTitle(true,true);titleMusic();}
  }
 }
 if(oldPhase==ki::ScreenPhase::Bonus){
  ++bonusTick;
  if(bonusPage<3&&((audioReady&&audio.consume_music_marker())||(!audioReady&&bonusTick>=(bonusPage==0?438:bonusPage==1?411:412)))){++bonusPage;bonusTick=0;}
  else if(bonusPage==3&&((audioReady&&audio.music_id()==0)||(!audioReady&&bonusTick>=533))){bonusPage=4;bonusTick=0;}
  if(bonusPage==4&&audioReady){if(bonusTick<115&&bonusTick%16==0)audio.play_sfx(1,6);if(bonusTick==203)audio.play_sfx(0,9);}
 }
 if(cmd!=ki::PresentationCommand::StepGame){command(cmd);return;}
 // B550/B94C displays the warp story before the original 120f post-text wait.
 if(game->state().stage==ki::ProgressStage::WarpPresentation&&!warpTextComplete){
  ++warpRevealAge;if(warpRevealAge>=60)++warpReveal;
  auto frame=gfx->interludeScreen(game->map().floorNumber,true,warpReveal/5);
  if(frame.present&&!frame.complete)return;
  warpTextComplete=true;if(audioReady&&frame.present&&frame.screen.paletteIndex>0x1E)audio.play_sfx(0,7);
 }
 const ki::Controls c=quoxQaDrive?ki::Controls{}:ki::mergeControls(ki::Controls{down(VK_LEFT),down(VK_RIGHT),down('Z')||down(VK_SPACE),down('X')||down(VK_SHIFT)},padState.motion);
 int oldState=game->player().state,oldVY=game->player().vy,oldLives=game->state().lives;bool oldGrounded=game->player().grounded;
 game->step(c);hudState.observe(*game);autoSaveSoloBoundary();rewardNotice.advance(game->events(),game->state().stage);if(internalQa)deathDiagnostic.observe(*game);
 const auto&p=game->player();
 renderedPose=gfx->selectPlayerPose(p.vx,p.vy,p.state,false,walkAccumulator);
 if(audioReady){
  if((oldVY==0&&p.vy<0)||(!oldGrounded&&p.grounded&&!(p.state&0xf0)))audio.play_sfx(1,6);
  bumpAudio(oldState,p.state);
  if(!(oldState&0x80)&&(p.state&0x80))audio.play_sfx(1,3);
 }
 bool continued=false;for(const auto&e:game->events()){if(e.type==ki::ProgressEventType::FloorStarted){debugWing=false;walkAccumulator=0;renderedPose=0;if(audioReady)audio.stop();}
  if(e.type==ki::ProgressEventType::WarpStarted){warpInitialTicks=game->state().warpTicks;warpRevealAge=warpReveal=0;warpTextComplete=false;}
  if(e.type==ki::ProgressEventType::CampaignCleared){campaignPage=-1;campaignPageTick=campaignHold=campaignClock=campaignCinematicTick=campaignPreludeMarkers=0;if(audioReady){audio.stop();audio.clear_music_marker();}}
  if(!audioReady)continue;lifeAudio(e,oldLives,continued);if(e.type==ki::ProgressEventType::KeyTaken)audio.play_sfx(0,2);
  else if(e.type==ki::ProgressEventType::TreasureOpened)treasureAudio(e);
  else if(e.type==ki::ProgressEventType::RegularClear)audio.stop();
  else if(e.type==ki::ProgressEventType::WarpStarted){audio.stop();audio.play_music(5);}
  else if(e.type==ki::ProgressEventType::DoorOpened)audio.play_sfx(2,2);
  else if(e.type==ki::ProgressEventType::PlayerDied){audio.stop();audio.play_sfx(2,3);}
 }
 presentation.observe(game->state(),game->events());
}
void pixelRect(int x,int y,int w,int h,uint32_t colour){
 for(int yy=std::max(0,y);yy<std::min(H,y+h);++yy)
  for(int xx=std::max(0,x);xx<std::min(W,x+w);++xx)pixels[yy*W+xx]=colour;
}
bool sprite(const ki::SpritePose& pose,const ki::NesPalette& pal,int worldX,int worldY,int playerBank,uint32_t ghostTint=0){
 bool wrote=false;
 const auto& floorMap=game->map();int cameraX=game->cameraX(),cameraY=game->cameraY();unsigned graphicsTicks=game->graphicsTicks();
 for(auto it=pose.pieces.rbegin();it!=pose.pieces.rend();++it)for(int dy=0;dy<16;++dy)for(int dx=0;dx<8;++dx){
  const auto& piece=*it;
  int x=worldX-cameraX+8+renderShift()+piece.dx+dx,y=worldY-cameraY+piece.dy+dy;
  if(x<0||x>=W||y<0||y>=H)continue;
  uint32_t v=gfx->spritePixel(floorMap,pal,piece.tile,piece.attributes,dx,dy,static_cast<uint8_t>(playerBank),graphicsTicks);
  if(v){pixels[y*W+x]=ghostTint?ki::blendGhost(pixels[y*W+x],v,ghostTint):v;wrote=true;}
 }
 return wrote;
}
void captionRaw(HDC dc,int x,int y,const std::wstring&s,COLORREF col){
 if(remapActive){
  int xx=x,yy=y,columns=std::max(1,(236-x)/8);
  for(size_t i=0;i<s.size();i++){if(i&&i%columns==0){xx=x;yy+=9;}for(int gy=-2;gy<8;gy++)for(int gx=0;gx<8;gx++)if(ki::spanishInk(*gfx,s[i],gx,gy)&&xx+gx<242&&yy+gy<188)SetPixelV(dc,xx+gx,yy+gy,col);xx+=8;}
  return;
 }
  SetBkMode(dc,TRANSPARENT);SetTextColor(dc,col);
 static HFONT jp=CreateFontW(-10,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,SHIFTJIS_CHARSET,OUT_TT_ONLY_PRECIS,CLIP_DEFAULT_PRECIS,NONANTIALIASED_QUALITY,FIXED_PITCH|FF_MODERN,L"MS Gothic");
 HGDIOBJ old=ki::japaneseUi()&&jp?SelectObject(dc,jp):nullptr;
 TextOutW(dc,x,y,s.c_str(),static_cast<int>(s.size()));if(old)SelectObject(dc,old);
}
void caption(HDC dc,int x,int y,const std::wstring&s,COLORREF col){captionRaw(dc,x,y,ki::uiText(s),col);}
void drawGhostLabels(HDC dc){
 if(!raceMode||game->state().stage!=ki::ProgressStage::Playing)return;
 const int cameraX=game->cameraX(),cameraY=game->cameraY();
 for(unsigned id=1;id<ghosts.size();id++){
  const auto&g=ghosts[id];if(id==raceNet.localId()||!g.showsOn(game->state().floor,true))continue;
  int gx=int(std::lround(g.x))-cameraX+8+renderShift(),gy=int(std::lround(g.y))-cameraY;
  if(gx+16<0||gx>=W||gy+24<0||gy>=H)continue;
  std::wstring label=raceName(id);
  static HFONT font=CreateFontW(-9,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,NONANTIALIASED_QUALITY,FIXED_PITCH|FF_MODERN,L"Consolas");
  HGDIOBJ old=font?SelectObject(dc,font):nullptr;SIZE ext{};GetTextExtentPoint32W(dc,label.c_str(),int(label.size()),&ext);
  int x=std::clamp(gx+8-int(ext.cx)/2,0,std::max(0,W-int(ext.cx))),y=std::max(0,gy-10);
  captionRaw(dc,x-1,y,label,RGB(0,0,0));captionRaw(dc,x+1,y,label,RGB(0,0,0));captionRaw(dc,x,y+1,label,RGB(0,0,0));
  uint32_t c=ghostTints[id];captionRaw(dc,x,y,label,RGB((c>>16)&255,(c>>8)&255,c&255));
  if(font&&old)SelectObject(dc,old);
 }
}
void drawRewardNotice(HDC dc){
 if(!rewardText||game->state().stage!=ki::ProgressStage::Playing||presentation.phase!=ki::ScreenPhase::Active)return;
 const wchar_t* text=rewardNotice.text();if(!text)return;
 // Native-pixel size and shadow only: no opaque rectangle covering obstacles.
 static HFONT font=CreateFontW(-9,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,NONANTIALIASED_QUALITY,FIXED_PITCH|FF_MODERN,L"Consolas");
 HGDIOBJ old=font?SelectObject(dc,font):nullptr;SIZE ext{};
 std::wstring label=ki::uiText(text);GetTextExtentPoint32W(dc,label.c_str(),int(label.size()),&ext);
 const int x=std::max(1,252+renderShift()-int(ext.cx)),y=53;
 caption(dc,x-1,y,label,RGB(0,0,0));caption(dc,x+1,y,label,RGB(0,0,0));caption(dc,x,y-1,label,RGB(0,0,0));caption(dc,x,y+1,label,RGB(0,0,0));
 COLORREF color=rewardNotice.code()==8?RGB(255,140,108):rewardNotice.code()==0?RGB(220,220,220):RGB(255,243,140);
 caption(dc,x,y,label,color);
 if(font&&old)SelectObject(dc,old);
}
void blitBuffer(HDC dc,const uint32_t* data,int w,int h){
 BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
 SetDIBitsToDevice(dc,0,0,w,h,0,0,0,h,data,&bi,DIB_RGB_COLORS);
}
void blit(HDC dc){blitBuffer(dc,pixels.data(),W,H);}
void staticScreen(HDC dc,const ki::StaticScreen& screen){
 auto pal=gfx->palette(screen.paletteIndex);
 for(int y=0;y<H;++y)for(int x=0;x<W;++x)pixels[y*W+x]=gfx->screenPixel(screen,pal,x,y);
 blit(dc);
}
void presentScreen(HDC dc,const ki::PresentationFrame& screen){
 auto pal=gfx->palette(screen.screen.paletteIndex);
 for(int y=0;y<H;++y)for(int x=0;x<W;++x)pixels[y*W+x]=gfx->presentationPixel(screen,pal,x,y);
 blit(dc);
}
void localizedStatic(HDC dc,const ki::StaticScreen& screen,ki::TextScene scene,int index,int lives=0,int time=0,int bonus=0){
 if(ki::japaneseUi()){staticScreen(dc,screen);return;}
 auto pal=gfx->palette(screen.paletteIndex);
 for(int y=0;y<H;++y)for(int x=0;x<W;++x)pixels[y*W+x]=gfx->screenPixel(screen,pal,x,y);
 if(ki::englishUi())ki::englishCard(pixels.data(),W,H,*gfx,scene,index,lives,time,bonus);else ki::spanishCard(pixels.data(),W,H,*gfx,scene,index,lives,time,bonus);
 blit(dc);
}
void localizedFrame(HDC dc,const ki::PresentationFrame& screen,ki::TextScene scene,int index){
 if(ki::japaneseUi()){presentScreen(dc,screen);return;}
 auto pal=gfx->palette(screen.screen.paletteIndex);
 for(int y=0;y<H;++y)for(int x=0;x<W;++x)pixels[y*W+x]=gfx->presentationPixel(screen,pal,x,y);
 if(ki::englishUi())ki::englishCard(pixels.data(),W,H,*gfx,scene,index);else ki::spanishCard(pixels.data(),W,H,*gfx,scene,index);blit(dc);
}
void translatedPresent(HDC dc,const ki::PresentationFrame& screen,ki::TextScene scene,int index){
 if(ki::japaneseUi()){presentScreen(dc,screen);return;}
 auto translation=ki::englishUi()?ki::englishMessage(scene,index):ki::spanishMessage(scene,index);
 if(!translation){presentScreen(dc,screen);return;}
 ki::PresentationFrame empty,full;
 switch(scene){
 case ki::TextScene::Attract:empty=gfx->attractStoryPage(index,0);full=gfx->attractStoryPage(index,-1);break;
 case ki::TextScene::Dialogue:empty=gfx->campaignDialogue(index,0);full=gfx->campaignDialogue(index,-1);break;
 case ki::TextScene::Interlude:case ki::TextScene::Warp:
  empty=gfx->interludeScreen(index,scene==ki::TextScene::Warp,0);
  full=gfx->interludeScreen(index,scene==ki::TextScene::Warp,-1);break;
 default:presentScreen(dc,screen);return;
 }
 auto pal=gfx->palette(screen.screen.paletteIndex);
 for(int y=0;y<H;++y)for(int x=0;x<W;++x)pixels[y*W+x]=gfx->presentationPixel(screen,pal,x,y);
 ki::translatedDialogue(pixels.data(),W,H,*gfx,screen,empty,full,*translation);
 blit(dc);
}
std::wstring uiWide(const std::string&s){return std::wstring(s.begin(),s.end());}
uint32_t menuWhite(){return ki::RetroGraphics::argb(gfx->palette(4)[15]);}
uint32_t menuBlack(){return ki::RetroGraphics::argb(gfx->palette(4)[0]);}
uint32_t menuGray(){return ki::RetroGraphics::argb(0x10);}
uint32_t menuAlert(){return ki::RetroGraphics::argb(0x16);}
void nesLineRaw(int x,int y,const std::wstring& s,uint32_t color){
 ki::spanishLine(pixels.data(),W,H,*gfx,x,y,s,color);
}
void nesLine(int x,int y,const std::wstring& s,uint32_t color){nesLineRaw(x,y,ki::uiText(s),color);}
void nesCenter(int y,const std::wstring&s,uint32_t color){auto t=ki::uiText(s);nesLineRaw(std::max(0,(W-int(t.size())*8)/2),y,t,color);}
void nesPointer(int x,int y){ki::menuCursor(pixels.data(),W,H,*gfx,x,y,gfx->palette(4));}
void nesStoneFrame(int x,int y,int w,int h){
 constexpr uint32_t stone=0xff686868u,lit=0xffa8a8a8u,shade=0xff3f3f3fu;
 pixelRect(x,y,w,2,stone);pixelRect(x,y+h-2,w,2,shade);pixelRect(x,y,2,h,lit);pixelRect(x+w-2,y,2,h,stone);
 for(int a=x+8;a<x+w-2;a+=8){pixelRect(a,y,1,2,menuBlack());pixelRect(a,y+h-2,1,2,menuBlack());}
 for(int a=y+8;a<y+h-2;a+=8){pixelRect(x,a,2,1,menuBlack());pixelRect(x+w-2,a,2,1,menuBlack());}
 pixelRect(x,y,2,2,lit);pixelRect(x+w-2,y+h-2,2,2,stone);
}
void nesMenuBackground(){std::fill(pixels.begin(),pixels.end(),menuBlack());nesStoneFrame(2,2,W-4,H-4);}
void drawRaceLobby(HDC dc){
 nesMenuBackground();auto white=menuWhite(),dim=menuGray();
 nesCenter(24,L"MULTIPLAYER",white);nesCenter(48,L"CARRERA 100 PISOS",white);
 nesCenter(72,raceHost?L"ANFITRION":L"INVITADO",dim);
 if(raceAbort){nesCenter(104,L"CONEXION INTERRUMPIDA",menuAlert());nesCenter(128,L"ESC / R: VOLVER",white);blit(dc);return;}
 int countdown=raceNet.countdownMs();
 if(countdown>=0){nesCenter(104,L"COMIENZA EN "+std::to_wstring((countdown+999)/1000),white);}
 else {nesCenter(104,L"ESPERANDO JUGADORES",white);nesCenter(128,raceHost?L"ENTER: INICIAR (2-4)":L"ANFITRION INICIA",dim);}
 if(!raceNet.connected()&&!raceNet.error().empty()){
  const auto err=raceNet.error();const wchar_t* msg=err.find("ncompatible")!=std::string::npos?L"ACTUALIZA AMBOS A V3":err.find("Incorrect room code")!=std::string::npos?L"CODIGO INCORRECTO":L"NO SE PUDO CONECTAR";
  nesCenter(152,msg,menuAlert());nesCenter(168,L"ESC/R: REINTENTAR",white);
 }else nesCenter(168,L"SIN PAUSA / SIN TRUCOS",dim);
 nesCenter(216,L"ESC: MENU",white);blit(dc);
}
void drawShell(HDC dc){
 auto white=menuWhite(),dim=menuGray(),black=menuBlack(),alert=menuAlert();
 if(shellPage==ShellPage::Home){
  auto title=gfx->titleScreen(false);auto pal=gfx->palette(title.paletteIndex);
  for(int y=0;y<H;y++)for(int x=0;x<W;x++)pixels[y*W+x]=gfx->screenPixel(title,pal,x,y);
  // The actual Start/Continue menu occupies this original tile-band.
  pixelRect(16,136,224,56,black);
  static const wchar_t* choices[]={L"JUGAR",L"OPCIONES",L"MULTIPLAYER"};
  for(int i=0;i<3;i++){int y=144+16*i;if(i==shellIndex)nesPointer(64,y);nesLine(80,y,choices[i],white);}
  blit(dc);return;
 }
 nesMenuBackground();
 if(shellPage==ShellPage::Multiplayer){
  auto view=multiplayerMenu.view();nesCenter(16,uiWide(view.title),white);
  int y=40,index=0;bool form=view.title=="CREAR SALA"||view.title=="UNIRSE A SALA";
  for(const auto& row:view.rows){
   bool field=form&&index<4;++index;if(y>184)break;
   if(row.selected)nesPointer(8,y);
   nesLine(24,y,uiWide(row.label),white);
   if(field){
    std::wstring value=row.value=="(Jugador N)"?ki::uiText(L"(Jugador N)"):uiWide(row.value);
    if(value.size()>27)value=L"..."+value.substr(value.size()-24);
    nesLineRaw(24,y+10,value+(row.editing?L"_":L""),row.editing?white:dim);
    y+=24;
   }else y+=16;
  }
  if(view.title=="CONFIRMAR IPv6 GLOBAL"){
   nesLine(16,96,L"SALA VISIBLE EN INTERNET",white);nesLine(16,112,L"SOLO AMIGOS - TCP SIN TLS",dim);nesLine(16,128,L"CONFIRMA LA IP EXPLICITA",dim);
  }else if(!view.message.empty()){
   auto msg=ki::uiText(uiWide(view.message));size_t cut=msg.size()>30?msg.rfind(L' ',30):msg.size();if(cut==std::wstring::npos||!cut)cut=std::min<size_t>(30,msg.size());
   nesLineRaw(8,192,msg.substr(0,cut),alert);if(msg.size()>cut)nesLineRaw(8,202,msg.substr(cut+(msg[cut]==L' '?1:0),30),alert);
  }
  nesLine(8,216,L"ENTER / ESC",dim);blit(dc);return;
 }
 if(shellPage==ShellPage::Profiles){
  nesCenter(16,L"PERFILES",white);
  for(int i=0;i<3;i++){
   int y=42+i*42;if(i==shellIndex)nesPointer(16,y);
   auto a=profileLoad(i+1);nesLine(32,y,L"PERFIL "+std::to_wstring(i+1),white);
   if(a.status==ki_profile::Status::Empty)nesLine(32,y+13,L"VACIO",dim);
   else if(a.status==ki_profile::Status::Corrupt)nesLine(32,y+13,L"GUARDADO DANADO",alert);
   else if(a.payload){
    auto &cp=a.payload->core;
    if(a.status==ki_profile::Status::Recovered)nesLine(32,y+13,L"COPIA DISPONIBLE",alert);
    else if(cp.mode==ki::GameCheckpointMode::Complete)nesLine(32,y+13,L"COMPLETADO",dim);
    else nesLine(32,y+13,L"PISO "+std::to_wstring(cp.targetFloor>60&&!a.payload->bonusUnlocked?cp.floor:cp.targetFloor),dim);
   }
  }
  if(shellIndex==3)nesPointer(16,176);nesLine(32,176,L"VOLVER",white);nesCenter(216,L"ENTER / ESC",dim);blit(dc);return;
 }
 if(shellPage==ShellPage::ProfileActions||shellPage==ShellPage::ProfileOverwrite){
  auto a=profileLoad(selectedProfile);nesCenter(16,L"PERFIL "+std::to_wstring(selectedProfile),white);
  if(shellPage==ShellPage::ProfileOverwrite){
   nesCenter(48,L"SOBRESCRIBIR PERFIL?",alert);nesCenter(64,L"SOLO ESTA RANURA",white);
   std::wstring opts[]={L"NO, VOLVER",L"SI, NUEVA PARTIDA"};for(int i=0;i<2;i++){int y=110+24*i;if(i==shellIndex)nesPointer(24,y);nesLine(40,y,opts[i],white);}
  }else{
   std::wstring opts[]={L"CONTINUAR",L"NUEVA PARTIDA",L"VOLVER"};for(int i=0;i<3;i++){int y=68+24*i;if(i==shellIndex)nesPointer(24,y);nesLine(40,y,opts[i],i==0&&!canContinueProfile(a)?dim:white);}
  }
  if(noticeTicks>0)nesCenter(186,controlNotice,alert);nesCenter(216,L"ENTER / ESC",dim);blit(dc);return;
 }
 if(shellPage==ShellPage::Pause||shellPage==ShellPage::PauseConfirm||shellPage==ShellPage::RaceLeave){if(shellPage==ShellPage::Pause){
   nesCenter(32,L"PAUSA",white);
   std::wstring choices[]={L"REANUDAR",L"OPCIONES",L"VOLVER AL TITULO"};
   for(int i=0;i<3;i++){int y=72+24*i;auto t=ki::uiText(choices[i]);int x=(W-int(t.size())*8)/2;if(i==shellIndex)nesPointer(std::max(8,x-16),y);nesLineRaw(x,y,t,white);}
  }else{
   bool race=shellPage==ShellPage::RaceLeave;
   nesCenter(32,race?L"ABANDONAR CARRERA?":L"VOLVER AL TITULO?",white);
   nesCenter(56,race?L"LA CARRERA SIGUE":L"GUARDADO AL INICIO DEL PISO",alert);
   std::wstring options[]={race?L"SEGUIR EN CARRERA":L"NO, VOLVER",race?L"SI, ABANDONAR":L"SI, VOLVER"};
   for(int i=0;i<2;i++){int y=104+24*i;auto t=ki::uiText(options[i]);int x=(W-int(t.size())*8)/2;if(i==shellIndex)nesPointer(std::max(8,x-16),y);nesLineRaw(x,y,t,white);}
  }
  if(noticeTicks>0)nesCenter(184,controlNotice,alert);nesCenter(208,L"SELECT / ESC: VOLVER",dim);blit(dc);return;
 }
 nesCenter(16,L"OPCIONES",white);
 std::wstring choices[]={rewardText?L"PREMIOS: SI":L"PREMIOS: NO",borderlessMaximized?L"VENTANA: MAXIMIZADA":L"VENTANA: NORMAL",ki::englishUi()?L"IDIOMA: INGLES":(spanishText?L"IDIOMA: ESPAÑOL":L"IDIOMA: JAPONÉS"),shareSkin?L"COMPARTIR SKIN: SI":L"COMPARTIR SKIN: NO",L"RESOLUCION: "+std::to_wstring(resolutionHeights[resolutionIndex])+L"P",animatedCutscenes?L"CINEMATICAS: ANIMADAS":L"CINEMATICAS: ORIGINAL",L"VOLVER"};
 for(int i=0;i<7;i++){int y=32+23*i;if(i==shellIndex)nesPointer(16,y);nesLine(32,y,choices[i],white);}
 nesCenter(200,L"F10: MODO VENTANA",dim);nesCenter(216,L"ENTER / ESC",dim);blit(dc);
}
constexpr uint8_t barrierPalette(bool active,int clock){return active&&(clock&1)?2:0;}
void draw(HDC dc){
 if(shellPage!=ShellPage::None){drawShell(dc);return;}
 using P=ki::ScreenPhase;
 if(raceMode&&(!racePlay.started()||raceAbort)){drawRaceLobby(dc);return;}
 const auto& st=game->state();
 auto score=static_cast<unsigned>(st.score/10);
 if(presentation.phase==P::BootLogo){staticScreen(dc,gfx->bootLogo());return;}
 if(presentation.phase==P::Opening){presentScreen(dc,gfx->openingCinematic(presentation.age,openingPhase,373));return;}
 if(presentation.phase==P::AttractNotice){localizedStatic(dc,gfx->attractNotice(std::max(0,presentation.age-4)),ki::TextScene::Notice,0);return;}
 if(presentation.phase==P::AttractStory){translatedPresent(dc,gfx->attractStoryPage(std::min(9,attractPage),std::max(0,attractPageTick-60)/4),ki::TextScene::Attract,std::min(9,attractPage));return;}
 if(presentation.phase==P::Title||presentation.phase==P::TitleMenu){
  auto screen=gfx->titleScreen(presentation.phase==P::TitleMenu,presentation.continueSelected);
  if(presentation.phase==P::Title)screen.paletteIndex=gfx->titleAttractPalette(presentation.age,(presentationClock-presentation.age)&3);
  localizedStatic(dc,screen,ki::TextScene::Title,presentation.phase==P::TitleMenu?(presentation.continueSelected?1:0):-1);return;
 }
 if(presentation.phase==P::StageCard){
  if(presentation.retryCard)localizedStatic(dc,gfx->retryCard(st.floor,st.lives,game->map().timeLimit,score),ki::TextScene::Retry,st.floor,st.lives,game->map().timeLimit);
  else localizedStatic(dc,gfx->stageCard(st.floor,st.lives,score),ki::TextScene::Stage,st.floor,st.lives,game->map().timeLimit);
  return;
 }
 if(presentation.phase==P::Intro){translatedPresent(dc,gfx->interludeAnimated(st.floor,false,introReveal/5,presentation.age),ki::TextScene::Interlude,st.floor);return;}
 if(presentation.phase==P::GameOver){localizedFrame(dc,gfx->gameOverScreen(st.floor,score),ki::TextScene::GameOver,st.floor);return;}
 if(presentation.phase==P::Clear&&presentation.age>=108){
  int remaining=std::max(0,st.remainingTime),steps=std::max(0,(presentation.age-156)/12);
  while(steps--&&remaining>0){if(remaining>=100)remaining%=100;else if(remaining>=10)remaining%=10;else remaining=0;}
  unsigned displayScore=score>=unsigned(remaining*10)?score-remaining*10:0;
  localizedStatic(dc,gfx->floorClearCard(st.floor,remaining,displayScore,remaining==0,st.remainingTime),ki::TextScene::Clear,st.floor,0,st.remainingTime,remaining);return;
 }
 if(presentation.phase==P::Campaign){
  if(campaignPage<0)presentScreen(dc,gfx->campaignCinematic(std::min(3373,campaignCinematicTick)));
  else if(campaignPage<5)translatedPresent(dc,gfx->campaignDialogue(campaignPage,std::max(0,campaignPageTick-17)/5),ki::TextScene::Dialogue,campaignPage);
  else localizedStatic(dc,gfx->campaignEndingCard(std::min(13,campaignPage-5)),ki::TextScene::CampaignCard,std::min(13,campaignPage-5));
  return;
 }
 if(presentation.phase==P::Bonus){
  if(bonusPage<4){localizedStatic(dc,gfx->endingCard(bonusPage),ki::TextScene::EndingCard,bonusPage);}
  else presentScreen(dc,gfx->endingEpilogueAtTick(bonusTick));
  return;
 }
 if(st.stage==ki::ProgressStage::WarpPresentation){translatedPresent(dc,gfx->interludeAnimated(st.floor,true,warpReveal/5,warpRevealAge+std::max(0,warpInitialTicks-st.warpTicks)),ki::TextScene::Warp,st.floor);return;}

 const auto& floorMap=game->map();
 const auto& player=game->player();
 const auto& progress=game->state();
 const auto& enemies=game->enemies();
 deathDiagnostic.startFrame(*game);
 int cameraX=game->cameraX(),cameraY=game->cameraY();unsigned graphicsTicks=game->graphicsTicks();
 auto pal=gfx->palette(2);
 for(int y=0;y<H;++y)for(int x=0;x<W;++x)pixels[y*W+x]=gfx->backgroundPixel(floorMap,pal,cameraX-8-renderShift()+x,cameraY-8+y);
 const uint8_t barrierAttr=barrierPalette(progress.effects.barrier,presentationClock);auto pose=(raceMode&&(st.stage==ki::ProgressStage::Dead||st.stage==ki::ProgressStage::GameOver))?gfx->deathPose(std::min(int(racePlay.delay()),111),progress.remainingTime<=0,0):presentation.phase==P::Death?gfx->deathPose(std::min(presentation.age,111),progress.remainingTime<=0,0):gfx->playerPose(renderedPose,barrierAttr);
 for(const auto&e:floorMap.entities){
  if(e.type<0x0A||e.type>0x0D)continue;
  if(e.type==0x0C&&progress.keyTaken)continue;
  if(e.type==0x0A&&progress.doorOpen)continue;
  if(e.type==0x0D){
   const auto& ts=progress.treasures;
   auto it=std::find_if(ts.begin(),ts.end(),[&](auto&c){return c.slot==e.slot;});
   if(it!=ts.end()&&it->opened){
    if(!it->gone&&progress.stage==ki::ProgressStage::Playing){
     auto prize=gfx->entityPose(0x15,unsigned(it->animationAge),int(it->reward));
     sprite(prize,pal,e.x,e.y-it->elevation(),pose.playerChrBank);
    }
    continue;
   }
  }
  auto obj=gfx->entityPose(e.type,graphicsTicks);
  sprite(obj,pal,e.x,e.y,pose.playerChrBank);
 }
 for(const auto&e:enemies.entities()){
  if(!e.active||!e.visible)continue;
  if(e.x/ki::FP-cameraX < -48-renderShift()||e.x/ki::FP-cameraX>BaseW+48+renderShift() || e.y/ki::FP-cameraY < -48||e.y/ki::FP-cameraY>H+48)continue;
  auto obj=gfx->entityPose(e.type,e.timer,e.state,e.direction<0?1:0,progress.effects.candle);
  if(obj.pieces.empty()){
   int x=ki::pixel(e.x)-cameraX+renderShift(),y=ki::pixel(e.y)-cameraY;
   pixelRect(x,y,8,8,e.supported?0xFFD278C0u:0xFF777777u);deathDiagnostic.noteActor(e.slot,x<W&&y<H&&x+8>0&&y+8>0);
  }else deathDiagnostic.noteActor(e.slot,sprite(obj,pal,ki::pixel(e.x),ki::pixel(e.y),pose.playerChrBank));
 }
 for(const auto&shot:enemies.projectiles())if(shot.active){auto obj=gfx->projectilePose(shot.attack,shot.animation);deathDiagnostic.noteProjectile(shot.ownerSlot,sprite(obj,pal,ki::pixel(shot.x),ki::pixel(shot.y),pose.playerChrBank));}
 if(raceMode)for(unsigned id=1;id<ghosts.size();++id){
  const auto&g=ghosts[id];if(!g.showsOn(progress.floor,progress.stage==ki::ProgressStage::Playing))continue;
  if(!remoteSkins[id].draw(pixels.data(),W,H,int(std::lround(g.x))-cameraX+8+renderShift(),int(std::lround(g.y))-cameraY,g.pose,191)){auto remotePose=gfx->playerPose(g.pose);sprite(remotePose,pal,int(std::lround(g.x)),int(std::lround(g.y)),remotePose.playerChrBank,ghostTints[id]);}
 }
 const bool deathSkin=(raceMode&&(st.stage==ki::ProgressStage::Dead||st.stage==ki::ProgressStage::GameOver))||presentation.phase==P::Death; const int skinPose=deathSkin?ki::skinDeathPose(raceMode?int(racePlay.delay()):presentation.age,progress.remainingTime<=0):renderedPose; if((!deathSkin&&st.stage!=ki::ProgressStage::Playing)||!localSkin.draw(pixels.data(),W,H,ki::pixel(player.x)-cameraX+8+renderShift(),ki::pixel(player.y)-cameraY,skinPose)) sprite(pose,pal,ki::pixel(player.x),ki::pixel(player.y),pose.playerChrBank);
 if(presentation.phase!=P::Death) sprite(gfx->timerHud(progress.remainingTime),pal,cameraX-8,cameraY,pose.playerChrBank);
 blit(dc);
 drawGhostLabels(dc);drawRewardNotice(dc);
 
 if(raceMode&&racePlay.waitingContinue()){
  RECT r{22+renderShift(),91,234+renderShift(),145};FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));
  caption(dc,30+renderShift(),99,L"SIN VIDAS",RGB(255,154,120));caption(dc,30+renderShift(),119,L"Enter / Start: continuar",RGB(240,241,250));
 }else if(raceMode&&racePlay.finished()){
  RECT r{22+renderShift(),91,234+renderShift(),145};FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));
  caption(dc,30+renderShift(),99,L"¡META ALCANZADA!",RGB(110,235,206));caption(dc,30+renderShift(),119,L"Tiempo "+raceTime(raceFinishedMs),RGB(240,241,250));
 }
}
// The same renderer used in WM_PAINT and the headless composition regression.
void drawControlOverlay(HDC dc){
 if((shellPage!=ShellPage::None||raceMode&&!racePlay.started())&&!remapActive)return;
 if(remapActive){
  RECT r{10,49,246,191};FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));
  auto strip=[&](RECT r,COLORREF c){auto b=CreateSolidBrush(c);if(b){FillRect(dc,&r,b);DeleteObject(b);}};
  strip({10,49,246,51},RGB(104,104,104));strip({10,189,246,191},RGB(63,63,63));strip({10,49,12,191},RGB(168,168,168));strip({244,49,246,191},RGB(104,104,104));
  COLORREF white=RGB(245,245,245),accent=RGB(180,230,255);
  caption(dc,17,54,L"CONFIGURAR MANDO",accent);
  auto name=directPad.name();if(name.size()>28)name=name.substr(0,28);
  captionRaw(dc,17,70,name,white);
  if(!genericRaw.connected){caption(dc,17,95,L"Conecta nuevamente el mando",white);}
  else if(remap.step<0){
   caption(dc,17,94,L"Deja palancas y botones libres",white);
   caption(dc,17,115,L"Enter: calibrar centro",white);
  }else if(remap.step<ki::ActionCount){
   const wchar_t* names[]={L"ASCENDER / A",L"CORRER / B",L"Correr alternativo",L"Start / pausa",L"Select / Back",L"Izquierda",L"Derecha",L"Arriba",L"Abajo"};
   caption(dc,17,92,L"Paso "+std::to_wstring(remap.step+1)+L"/9",accent);
   caption(dc,17,110,names[remap.step],white);
   caption(dc,17,131,remap.duplicate?L"Boton ya usado; intenta otro":remap.armed?L"Pulsa boton o mueve direccion":L"Suelta el control primero",white);
   caption(dc,17,151,L"Enter: conservar valor base",white);
  }
  caption(dc,17,173,L"Esc: cancelar",accent);
 }else if(noticeTicks>0){
  int yy=raceMode?28:5;RECT r{6+renderShift(),yy,250+renderShift(),yy+17};FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));caption(dc,9+renderShift(),yy+1,controlNotice,RGB(245,245,245));
 }
}
void drawRaceFrame(HDC dc){
 static std::vector<uint32_t> frame(RaceW*RaceH);
 GdiFlush();std::copy_n(nativeFrame.data(),RaceW*RaceH,frame.data());
 auto rows=ki::hudRows(racePeers,raceNet.localId(),raceLocal,raceNet.connected(),raceNet.elapsedMs(),raceFinishedMs);
 ki::renderRaceHud(frame.data(),*gfx,rows,raceNet.localId(),raceNet.elapsedMs(),deathDiagnostic.enabled());
 blitBuffer(dc,frame.data(),RaceW,RaceH);
}
bool composeLegacyClient(int w,int h){
 // Same logical camera. Solo option or experimental panorama for active race.
 const bool raceWide=raceMode&&racePlay.started()&&!raceAbort;
 W=((raceWide||(!raceMode&&widePreview))&&shellPage==ShellPage::None&&!remapActive&&
  (presentation.phase==ki::ScreenPhase::Active||presentation.phase==ki::ScreenPhase::Death)&&
  game->state().stage!=ki::ProgressStage::WarpPresentation)?WideW:BaseW;
 pixels.resize(W*H);
 if(!nativeFrame.ensure(W,H)||!clientFrame.ensure(w,h))return false;
 draw(nativeFrame.dc());
 drawControlOverlay(nativeFrame.dc());
 RECT all{0,0,w,h};FillRect(clientFrame.dc(),&all,(HBRUSH)GetStockObject(BLACK_BRUSH));
 const int totalW=raceMode?RaceW:W,totalH=raceMode?RaceH:H;
 int scale=std::max(1,std::min(w/totalW,h/totalH));
 int ww=totalW*scale,hh=totalH*scale;
 if(raceMode&&(ww>w||hh>h)){ww=std::max(1,std::min(w,h*RaceW/RaceH));hh=std::max(1,ww*RaceH/RaceW);}
 int left=std::max(0,(w-ww)/2),top=std::max(0,(h-hh)/2);
 SetStretchBltMode(clientFrame.dc(),COLORONCOLOR);
 if(raceMode){
  if(!racePanel.ensure(RaceW,RaceH))return false;
  if(W==RaceW){drawRaceFrame(racePanel.dc());}
  else{RECT frame{0,0,RaceW,RaceH};FillRect(racePanel.dc(),&frame,(HBRUSH)GetStockObject(BLACK_BRUSH));
   if(!BitBlt(racePanel.dc(),(RaceW-W)/2,0,W,H,nativeFrame.dc(),0,0,SRCCOPY))return false;}
  return StretchBlt(clientFrame.dc(),left,top,ww,hh,racePanel.dc(),0,0,RaceW,RaceH,SRCCOPY)!=0;
 }
 return StretchBlt(clientFrame.dc(),left,top,ww,hh,nativeFrame.dc(),0,0,W,H,SRCCOPY)!=0;
}
#include "quox_render.inc"
bool composeClient(int w,int h){
 if(legacyLayoutQa)return composeLegacyClient(w,h);
 W=BaseW;pixels.resize(W*H);
 if(w<=0||h<=0||!nativeFrame.ensure(W,H)||!clientFrame.ensure(w,h)||!towerFrame.ensure(ki_hud::Width,ki_hud::Height))return false;
 draw(nativeFrame.dc());drawControlOverlay(nativeFrame.dc());GdiFlush();
 if(renderQuoxVideo(w,h))return true;
 auto* out=towerFrame.mutableData();const auto* original=nativeFrame.data();
 auto color=[](int r,int g,int b){return 0xff000000u|(uint32_t(r)<<16)|(uint32_t(g)<<8)|uint32_t(b);};
 auto text=[&](uint32_t* dst,std::wstring_view t,int x,int y,uint32_t c,int scale,ki_hud::Align align){
  int width=int(t.size())*8*scale;if(align==ki_hud::Align::Center)x-=width/2;else if(align==ki_hud::Align::Right)x-=width;
  for(wchar_t ch:t){for(int yy=-2;yy<8;yy++)for(int xx=0;xx<8;xx++)if(ki::spanishInk(*gfx,ch,xx,yy)){
    for(int dy=0;dy<scale;dy++)for(int dx=0;dx<scale;dx++){
     int px=x+xx*scale+dx,py=y+yy*scale+dy;if(px>=0&&px<ki_hud::Width&&py>=0&&py<ki_hud::Height&&(px<ki_hud::GameX||px>=ki_hud::GameX+ki_hud::GameWidth))dst[py*ki_hud::Width+px]=c;
    }
  }x+=8*scale;}
 };
 using P=ki::ScreenPhase;auto phase=presentation.phase;
 bool showHud=shellPage==ShellPage::None&&((raceMode&&racePlay.started()&&!raceAbort)||(!raceMode&&(phase==P::Active||phase==P::StageCard||phase==P::Death||phase==P::Clear||phase==P::GameOver)));
 if(showHud){
  auto& st=game->state();ki_hud::HudView v;v.floor=st.floor;v.unlocked=hudState.bonusUnlocked;v.visibleFloors=v.unlocked?std::max(st.floor,hudState.visibleFloors()):60;
  v.floorStatus=hudState.floors;if(st.floor>=1&&st.floor<=100&&v.floorStatus[st.floor]==ReleaseHudState::Future)v.floorStatus[st.floor]=ReleaseHudState::Visited;v.lives=st.lives;v.deaths=hudState.deaths;v.time=std::max(0,st.remainingTime);v.score=st.score;v.hasKey=st.keyTaken;v.doors=st.doorOpen?1:0;v.raceMode=raceMode;
  if(ki::japaneseUi())v.labels={L"かい",L"ライフ",L"ミス",L"じかん",L"とくてん",L"かぎ",L"とう",L"あり",L"なし",L"レース"};
  else if(ki::englishUi())v.labels={L"FLOOR",L"LIVES",L"DEATHS",L"TIME",L"SCORE",L"KEY",L"TOWER",L"YES",L"NO",L"RACE"};else v.labels={L"PISO",L"VIDAS",L"MUERTES",L"TIEMPO",L"PUNTOS",L"LLAVE",L"TORRE",L"SÍ",L"NO",L"CARRERA"};
  if(!raceMode&&(phase==P::Clear||phase==P::StageCard)){
   v.transition=phase==P::Clear?1:2;
   if(phase==P::Clear){
    v.transitionTitle=v.labels.floor;
    v.transitionText=ki::englishUi()?L"FLOOR CLEAR":ki::japaneseUi()?L"クリア":L"SUPERADO";
    v.secondaryLabel=ki::englishUi()?L"NEXT FLOOR":ki::japaneseUi()?L"つぎのかい":L"SIGUIENTE";
    if(st.requestedFloor>st.floor&&(v.unlocked||st.requestedFloor<=60))v.secondaryFloor=st.requestedFloor;
   }else{
    v.transitionTitle=presentation.retryCard?(ki::englishUi()?L"RETRY":ki::japaneseUi()?L"もういちど":L"REINTENTO"):(ki::englishUi()?L"NEXT FLOOR":ki::japaneseUi()?L"つぎのかい":L"SIGUIENTE");
    v.transitionText=ki::englishUi()?L"GET READY":ki::japaneseUi()?L"じゅんび":L"PREPÁRATE";
    auto cp=game->checkpoint();int prev=cp.floor;
    if(!presentation.retryCard&&prev==st.floor&&st.floor==61&&hudState.floors[60]==ReleaseHudState::Cleared)prev=60;
    if(!presentation.retryCard&&prev>=1&&prev<st.floor&&hudState.floors[prev]==ReleaseHudState::Cleared){
      v.secondaryFloor=prev;v.secondaryLabel=ki::englishUi()?L"CLEARED":ki::japaneseUi()?L"クリア":L"SUPERADO";
    }
   }
  }
  std::array<std::wstring,4> names{};
  if(raceMode){
   if(ki::japaneseUi())v.labels.score=L"てん";else v.labels.score=L"PTS";
   auto rows=ki::hudRows(racePeers,raceNet.localId(),raceLocal,raceNet.connected(),raceNet.elapsedMs(),raceFinishedMs);
   for(size_t i=0;i<rows.size()&&i<4;i++){
    auto& r=rows[i];names[i]=ki::hudName(r);uint32_t tint=ki::RaceHudTint[std::clamp<unsigned>(r.id,1,4)];
    int rf=int(r.state.floor);if(!v.unlocked&&rf>60)rf=0;
    v.racers[i]={names[i],rf,uint8_t(tint>>16),uint8_t(tint>>8),uint8_t(tint),r.id==raceNet.localId(),r.online,int(i+1)};
    ++v.racerCount;
   }
  }
  ki_hud::render(out,original,color,text,v);
 }else{
  std::fill(out,out+ki_hud::Width*ki_hud::Height,0xff000000u);
  for(int y=0;y<H;y++)std::copy_n(original+y*BaseW,BaseW,out+(y+ki_hud::GameY)*ki_hud::Width+ki_hud::GameX);
 }
 RECT all{0,0,w,h};FillRect(clientFrame.dc(),&all,(HBRUSH)GetStockObject(BLACK_BRUSH));
 // Fit the complete 16:9 presentation proportionally; at integer multiples
 // of 480x270 use exact nearest-neighbour pixels, otherwise uniform fit.
 int ww=w,hh=h;if(int64_t(w)*9>int64_t(h)*16)ww=std::max(1,h*16/9);else hh=std::max(1,w*9/16);
 int left=(w-ww)/2,top=(h-hh)/2;SetStretchBltMode(clientFrame.dc(),COLORONCOLOR);
 return StretchBlt(clientFrame.dc(),left,top,ww,hh,towerFrame.dc(),0,0,ki_hud::Width,ki_hud::Height,SRCCOPY)!=0;
}
#include "quox_test.inc"
HICON kiAppIcon(HINSTANCE instance,bool small){int x=GetSystemMetrics(small?SM_CXSMICON:SM_CXICON),y=GetSystemMetrics(small?SM_CYSMICON:SM_CYICON);return static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,x,y,LR_SHARED));}
void setKiWindowIcons(HWND window,HINSTANCE instance){if(auto i=kiAppIcon(instance,false))SendMessageW(window,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(i));if(auto i=kiAppIcon(instance,true))SendMessageW(window,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(i));}
bool unsupportedStartupOption(std::wstring_view option){return option.rfind(L"--",0)==0;}
#include "rom_picker_test.inc"
int headlessProfiles(const std::filesystem::path& path,const std::filesystem::path& manifest){
 std::ofstream report(path);if(!report)throw std::runtime_error("profile report");
 profilesRoot=path;profilesRoot+=L"-fixture-profiles";if(std::filesystem::exists(profilesRoot))throw std::runtime_error("profile fixture exists");
 auto root=manifest.parent_path().parent_path().parent_path();std::ifstream csv(manifest);std::string line;std::getline(csv,line);std::filesystem::path route1,route60;
 while(std::getline(csv,line)){auto a=line.find(','),b=line.find(',',a+1);if(a==line.npos||b==line.npos)continue;int n=std::stoi(line.substr(0,a));auto route=root/std::filesystem::path(line.substr(a+1,b-a-1));if(n==1)route1=route;if(n==60)route60=route;}
 auto capture=[&](const wchar_t* suffix){if(!composeClient(480,270))throw std::runtime_error("profile compose");GdiFlush();auto target=path;target+=suffix;std::ofstream f(target,std::ios::binary);BITMAPFILEHEADER bh{};BITMAPINFOHEADER bi{};bh.bfType=0x4d42;bh.bfOffBits=sizeof(bh)+sizeof(bi);bi.biSize=sizeof(bi);bi.biWidth=480;bi.biHeight=-270;bi.biPlanes=1;bi.biBitCount=32;bi.biCompression=BI_RGB;bi.biSizeImage=480*270*4;bh.bfSize=bh.bfOffBits+bi.biSizeImage;f.write((char*)&bh,sizeof(bh));f.write((char*)&bi,sizeof(bi));f.write((const char*)towerFrame.data(),bi.biSizeImage);if(!f)throw std::runtime_error("profile capture");};
 auto selectSlot=[&](int slot){presentation.showTitle(false);homeMenu();selectedProfile=slot;handleKey(VK_RETURN);if(shellPage!=ShellPage::Profiles||shellIndex!=slot-1)throw std::runtime_error("profile selector");handleKey(VK_RETURN);if(shellPage!=ShellPage::ProfileActions)throw std::runtime_error("slot actions");};
 auto get=[&](int n){auto a=profileLoad(n);if(!a.payload)throw std::runtime_error("slot missing "+std::to_string(n));return *a.payload;};
 auto tick=[&](ki::Controls c){game->step(c);hudState.observe(*game);autoSaveSoloBoundary();};
 auto run=[&](const std::filesystem::path& route){std::ifstream in(route);std::string magic;int floor;in>>magic>>floor;if(magic!="KI_REPLAY_V1"||floor!=game->state().floor)throw std::runtime_error("profile route");int len,mask;while(in>>len>>mask)for(int i=0;i<len;i++)tick({bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8)});};
 using M=ki::GameCheckpointMode;using S=ki::ProgressStage;
 applyLanguage(ki::UiLanguage::English);presentation.showTitle(false);homeMenu();handleKey(VK_RETURN);capture(L"-en-empty-slots.bmp");
 handleKey(VK_RETURN);if(shellPage!=ShellPage::ProfileActions||shellIndex!=1)throw std::runtime_error("empty slot default");
 handleKey(VK_RETURN);if(activeProfile!=1||shellPage!=ShellPage::None||get(1).core.mode!=M::Fresh||get(1).core.lives!=3)throw std::runtime_error("first profile creation");
 presentation.enter(ki::ScreenPhase::Active);run(route1);if(game->state().stage!=S::AwaitFloor||game->state().requestedFloor!=2)throw std::runtime_error("F1 clear");
 auto boundary=get(1);if(boundary.core.targetFloor!=2||boundary.floors[1]!=ReleaseHudState::Cleared)throw std::runtime_error("autosave missing next floor");presentation.enter(ki::ScreenPhase::Clear);presentation.age=120;capture(L"-en-floor-clear.bmp");
 tick({});auto checkpoint=get(1);if(game->state().floor!=2||checkpoint.core.targetFloor!=2||checkpoint.floors[2]!=ReleaseHudState::Visited||checkpoint.core.score!=game->state().score)throw std::runtime_error("floor entry autosave");presentation.stageCard(false);capture(L"-en-next-floor.bmp");presentation.enter(ki::ScreenPhase::Active);
 // Mid-floor changes cannot replace the canonical checkpoint; title saves
 // same entry state and explicit Continue restores floor/time/lives/score.
 auto entryHash=game->fingerprint();for(int i=0;i<30;i++)tick({false,true,false,true});
 handleKey(VK_TAB);handleKey(VK_DOWN);handleKey(VK_DOWN);handleKey(VK_RETURN);if(shellPage!=ShellPage::PauseConfirm)throw std::runtime_error("profile pause confirm");handleKey(VK_DOWN);handleKey(VK_RETURN);
 if(shellPage!=ShellPage::Home||get(1).core.score!=checkpoint.core.score)throw std::runtime_error("profile title checkpoint");
 selectSlot(1);if(shellIndex!=0)throw std::runtime_error("continue default");handleKey(VK_RETURN);if(game->fingerprint()!=entryHash||activeProfile!=1)throw std::runtime_error("checkpoint resume mismatch");
 report<<"PASS slot1 new, F1 clear and F2 entry auto-save, title confirmation, Continue exact entry fingerprint.\n";
 // Slot2 receives a legitimate observed warp route in isolated F6 fixture.
 selectSlot(2);handleKey(VK_RETURN);if(activeProfile!=2)throw std::runtime_error("slot2 start");
 auto slot1Bytes=ki_profile::readBytes(ki_profile::file(profilesRoot,1));game=std::make_unique<ki::Game>(*rom,6);hudState.reset();hudState.visit(6);presentation.enter(ki::ScreenPhase::Active);
 run(path.parent_path()/L"warp-6-to-11.kir");auto warp=get(2);
 if(warp.core.targetFloor!=11||warp.floors[6]!=ReleaseHudState::Visited||warp.floors[11]!=ReleaseHudState::Visited)throw std::runtime_error("warp save");
 for(int n=7;n<11;n++)if(warp.floors[n]!=ReleaseHudState::Skipped)throw std::runtime_error("warp history");
 if(ki_profile::readBytes(ki_profile::file(profilesRoot,1))!=slot1Bytes)throw std::runtime_error("slot2 changed slot1");
 selectSlot(2);handleKey(VK_RETURN);if(game->state().floor!=11||hudState.floors[8]!=ReleaseHudState::Skipped||hudState.floors[11]!=ReleaseHudState::Visited)throw std::runtime_error("warp restore");
 report<<"PASS slot2 observed F6->11 warp auto-save and restore; F7-10 skipped, slot1 byte-identical.\n";
 // Slot3 natural timeouts, retry save immediately, game over and Continue.
 selectSlot(3);handleKey(VK_RETURN);if(activeProfile!=3)throw std::runtime_error("slot3 start");presentation.enter(ki::ScreenPhase::Active);
 for(int death=1;death<=3;death++){
  int steps=0;while(game->state().stage!=S::Dead&&game->state().stage!=S::GameOver&&steps++<10000)tick({});
  auto a=get(3);if(a.deaths!=unsigned(death)||a.core.lives!=3-death||a.core.mode!=(death<3?M::Retry:M::GameOver))throw std::runtime_error("death checkpoint "+std::to_string(death));
  if(death<3){selectSlot(3);handleKey(VK_RETURN);if(game->state().lives!=3-death||hudState.deaths!=unsigned(death))throw std::runtime_error("retry load life duplication");presentation.enter(ki::ScreenPhase::Active);}
 }
 selectSlot(3);handleKey(VK_RETURN);if(game->state().lives!=3||hudState.deaths!=3)throw std::runtime_error("continue gameover");tick({});
 report<<"PASS slot3 three real deaths save decremented lives immediately, retry reload no duplication, gameover Continue legitimate.\n";
 // Real F60 campaign boundary: save after clear without disclosing extras.
 game=std::make_unique<ki::Game>(*rom,60);hudState.reset();hudState.visit(60);presentation.enter(ki::ScreenPhase::Active);run(route60);
 auto finale=get(3);if(finale.core.mode!=M::CampaignInterlude||finale.bonusUnlocked||finale.floors[60]!=ReleaseHudState::Cleared)throw std::runtime_error("campaign spoiler save");
 selectSlot(3);handleKey(VK_RETURN);if(presentation.phase!=ki::ScreenPhase::Campaign||hudState.bonusUnlocked)throw std::runtime_error("campaign restore");
 // Only the original credits continuation command unlocks bonus.
 presentation.showTitle(true,true);command(ki::PresentationCommand::ContinueBonus);
 auto bonus=get(3);if(!bonus.bonusUnlocked||bonus.core.targetFloor!=61||bonus.floors[60]!=ReleaseHudState::Cleared||bonus.floors[61]!=ReleaseHudState::Visited)throw std::runtime_error("bonus save");
 report<<"PASS F60 actual campaign clear saves without spoiler; legitimate ContinueBonus persists F61 unlocked and history.\n";
 selectedProfile=1;homeMenu();handleKey(VK_RETURN);applyLanguage(ki::UiLanguage::English);capture(L"-en-three-valid-slots.bmp");
 // A race must never update any profile, even on a real local clear.
 auto beforeRace=ki_profile::readBytes(ki_profile::file(profilesRoot,1));raceMode=true;activeProfile=1;game=std::make_unique<ki::Game>(*rom,1);hudState.reset();run(route1);if(!saveActiveProfile()||ki_profile::readBytes(ki_profile::file(profilesRoot,1))!=beforeRace)throw std::runtime_error("race wrote profile");raceMode=false;
 report<<"PASS real local F1 clear in race mode never writes active profile.\n";
 // CRC/ROM/schema/slot validation, atomic failure, backup recovery in the
 // explicitly isolated fixture directory only.
 auto clean=ki_profile::readBytes(ki_profile::file(profilesRoot,3));auto altered=clean;altered[10]^=1;
 if(ki_profile::decode(3,altered)||ki_profile::decode(2,clean))throw std::runtime_error("corrupt or cross-slot accepted");
 auto f=ki_profile::file(profilesRoot,3);{std::ofstream broken(f,std::ios::binary|std::ios::trunc);broken.write("KIS",3);}
 auto recovered=profileLoad(3);if(recovered.status!=ki_profile::Status::Recovered||!recovered.payload)throw std::runtime_error("backup recovery");selectSlot(3);handleKey(VK_RETURN);if(activeProfile!=3||game->checkpoint().mode!=recovered.payload->core.mode)throw std::runtime_error("backup actual resume");
 auto failDir=profilesRoot/L"atomic-failure";std::filesystem::create_directories(ki_profile::file(failDir,1));
 if(ki_profile::save(failDir,1,checkpoint)||!std::filesystem::is_directory(ki_profile::file(failDir,1)))throw std::runtime_error("atomic failure replaced target");
 report<<"PASS CRC/slot rejection and truncated primary recovers validated backup; atomic failure leaves target untouched.\n";
 selectSlot(1);homeMenu();handleKey(VK_RETURN);applyLanguage(ki::UiLanguage::English);capture(L"-en-filled-slots.bmp");applyLanguage(ki::UiLanguage::Spanish);capture(L"-es-filled-slots.bmp");applyLanguage(ki::UiLanguage::Japanese);capture(L"-ja-filled-slots.bmp");applyLanguage(ki::UiLanguage::English);
 handleKey(VK_RETURN);auto before=ki_profile::readBytes(ki_profile::file(profilesRoot,1));auto s2=ki_profile::readBytes(ki_profile::file(profilesRoot,2));auto s3=ki_profile::readBytes(ki_profile::file(profilesRoot,3));handleKey(VK_DOWN);handleKey(VK_RETURN);
 if(shellPage!=ShellPage::ProfileOverwrite||shellIndex!=0)throw std::runtime_error("overwrite confirmation default");capture(L"-en-overwrite-confirm.bmp");handleKey(VK_RETURN);if(ki_profile::readBytes(ki_profile::file(profilesRoot,1))!=before)throw std::runtime_error("No overwrote save");
 handleKey(VK_RETURN);handleKey(VK_DOWN);handleKey(VK_RETURN);
 if(activeProfile!=1||get(1).core.mode!=M::Fresh||ki_profile::readBytes(ki_profile::file(profilesRoot,2))!=s2||ki_profile::readBytes(ki_profile::file(profilesRoot,3))!=s3)throw std::runtime_error("overwrite changed other slots");
 report<<"PASS overwrite defaults NO, explicit YES only resets selected slot, other files identical, three-language profile screenshots.\n";
 return 0;
}
int headlessTower(const std::filesystem::path& path,const std::filesystem::path& manifest){
 std::ofstream report(path);if(!report)throw std::runtime_error("tower report");
 auto checkCenter=[&](int w=480,int h=270){
  if(!composeClient(w,h)||W!=BaseW||towerFrame.width()!=480||towerFrame.height()!=270)throw std::runtime_error("release raster dimensions");GdiFlush();
  for(int y=0;y<H;y++)for(int x=0;x<BaseW;x++)if(towerFrame.data()[(y+ki_hud::GameY)*480+x+ki_hud::GameX]!=nativeFrame.data()[y*BaseW+x])throw std::runtime_error("tower changed central NES raster");
 };
 auto capture=[&](const wchar_t* n){checkCenter();auto dst=path;dst+=n;std::ofstream f(dst,std::ios::binary);BITMAPFILEHEADER bh{};BITMAPINFOHEADER bi{};bh.bfType=0x4d42;bh.bfOffBits=sizeof(bh)+sizeof(bi);bi.biSize=sizeof(bi);bi.biWidth=480;bi.biHeight=-270;bi.biPlanes=1;bi.biBitCount=32;bi.biCompression=BI_RGB;bi.biSizeImage=480*270*4;bh.bfSize=bh.bfOffBits+bi.biSizeImage;f.write((char*)&bh,sizeof(bh));f.write((char*)&bi,sizeof(bi));f.write((const char*)towerFrame.data(),bi.biSizeImage);if(!f)throw std::runtime_error("tower capture");};
 std::ifstream csv(manifest);std::string line;std::getline(csv,line);std::filesystem::path root=manifest.parent_path().parent_path().parent_path();unsigned floors=0;uint64_t frames=0,samples=0;std::filesystem::path route60;
 while(std::getline(csv,line)){
  auto a=line.find(','),b=line.find(',',a+1);if(a==line.npos||b==line.npos)throw std::runtime_error("manifest row");
  int n=std::stoi(line.substr(0,a));auto route=root/std::filesystem::path(line.substr(a+1,b-a-1));if(n==60)route60=route;
  std::ifstream in(route);std::string magic;int f;in>>magic>>f;if(magic!="KI_REPLAY_V1"||f!=n)throw std::runtime_error("route invalid");
  game=std::make_unique<ki::Game>(*rom,n);ki::Game baseline(*rom,n);hudState.reset();
  // Fixture initializes isolated bonus levels with legitimate presentation state;
  // original campaign entitlement tested separately below.
  if(n>60){hudState.resumeBonus();hudState.revealTicks=180;}hudState.visit(n);
  presentation.enter(ki::ScreenPhase::Active);shellPage=ShellPage::None;raceMode=false;walkAccumulator=0;rewardNotice.clear();int len=0,mask=0,ticks=0;bool won=false;
  while(in>>len>>mask){if(len<1||len>200000||mask<0||mask>15)throw std::runtime_error("route row");for(int i=0;i<len;i++){
   ki::Controls c{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8)};game->step(c);baseline.step(c);hudState.observe(*game);hudState.tick();++ticks;++frames;const auto&p=game->player();renderedPose=gfx->selectPlayerPose(p.vx,p.vy,p.state,false,walkAccumulator);
   if(game->fingerprint()!=baseline.fingerprint())throw std::runtime_error("tower mutated game");
   for(auto&e:game->events())if(e.type==ki::ProgressEventType::RegularClear||e.type==ki::ProgressEventType::CampaignCleared||e.type==ki::ProgressEventType::BonusCleared)won=true;
   if(ticks==1||ticks%30==0){checkCenter();++samples;}
  }}
  if(!won||hudState.floors[n]!=ReleaseHudState::Cleared)throw std::runtime_error("tower route incomplete or no actual clear state "+std::to_string(n));++floors;
 }
 report<<"PASS "<<floors<<" floors, "<<frames<<" input steps, "<<samples<<" central pixel checks, game state unchanged.\n";
 auto run=[&](const std::filesystem::path& route){std::ifstream in(route);std::string magic;int floor;in>>magic>>floor;if(magic!="KI_REPLAY_V1"||floor!=game->state().floor)throw std::runtime_error("fixture route");
  int len,mask;while(in>>len>>mask)for(int i=0;i<len;i++){game->step({bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8)});hudState.observe(*game);}};
 // Initial render and proportional output under all supported window sizes.
 game=std::make_unique<ki::Game>(*rom,1);hudState.reset();presentation.enter(ki::ScreenPhase::Active);renderedPose=0;applyLanguage(ki::UiLanguage::English);capture(L"-en-initial.bmp");applyLanguage(ki::UiLanguage::Spanish);capture(L"-es-initial.bmp");applyLanguage(ki::UiLanguage::Japanese);capture(L"-ja-initial.bmp");
 for(auto size:{std::pair<int,int>{1280,720},{1600,900},{1920,1080},{1600,1000},{1000,600}}){
  checkCenter(size.first,size.second);int w=size.first,h=size.second;int ww=w,hh=h;if(int64_t(w)*9>int64_t(h)*16)ww=h*16/9;else hh=w*9/16;
  int x=(w-ww)/2,y=(h-hh)/2;
  if(x&&((clientFrame.data()[0]&0xffffffu)||(clientFrame.data()[w-1]&0xffffffu)))throw std::runtime_error("pillarbox");
  if(y&&((clientFrame.data()[0]&0xffffffu)||(clientFrame.data()[(h-1)*w]&0xffffffu)))throw std::runtime_error("letterbox");
  if(w==1920&&h==1080){for(int yy=0;yy<270;yy++)for(int xx=0;xx<480;xx++)for(int dy=0;dy<4;dy++)for(int dx=0;dx<4;dx++)if((clientFrame.data()[(yy*4+dy)*w+xx*4+dx]&0xffffffu)!=(towerFrame.data()[yy*480+xx]&0xffffffu))throw std::runtime_error("1080p not integer exact");}
 }
 report<<"PASS proportional 720p/900p/1080p, non-16:9 letter/pillar box, 1080p integer 4x exact.\n";
 // Reveal only after actual floor60 clear and bonus continuation command.
 game=std::make_unique<ki::Game>(*rom,60);hudState.reset();presentation.enter(ki::ScreenPhase::Active);applyLanguage(ki::UiLanguage::Spanish);capture(L"-60-before.bmp");run(route60);
 if(game->state().stage!=ki::ProgressStage::CampaignInterlude||hudState.floors[60]!=ReleaseHudState::Cleared||hudState.bonusUnlocked||hudState.visibleFloors()!=60)throw std::runtime_error("spoiler before campaign reveal");
 // Campaign UI itself still shows no tower. The original continuation from the
 // title is represented by the exact same command used after credits.
 presentation.showTitle(true,true);capture(L"-60-credits-title.bmp");command(ki::PresentationCommand::ContinueBonus);
 if(!hudState.bonusUnlocked||hudState.revealTicks||game->state().floor!=61)throw std::runtime_error("bonus unlock");
 presentation.enter(ki::ScreenPhase::Active);capture(L"-61-early.bmp");for(int i=0;i<90;i++)hudState.tick();capture(L"-61-growing.bmp");for(int i=0;i<90;i++)hudState.tick();if(hudState.visibleFloors()!=100)throw std::runtime_error("extension incomplete");capture(L"-es-extra.bmp");applyLanguage(ki::UiLanguage::Japanese);capture(L"-ja-extra.bmp");applyLanguage(ki::UiLanguage::English);capture(L"-en-extra.bmp");
 report<<"PASS actual floor60 clear keeps 60 hidden until ContinueBonus; growth 0/90/180 visual ticks and current floor exact; 100 only after reveal.\n";
  // Actual natural timeout death, retry, game over and Continue from the normal
 // native step path. No injected life or death state and no debug key.
 game=std::make_unique<ki::Game>(*rom,1);hudState.reset();hudState.visit(1);presentation.enter(ki::ScreenPhase::Active);
 for(int death=1;death<=3;death++){
  int steps=0;while(game->state().stage!=ki::ProgressStage::Dead&&game->state().stage!=ki::ProgressStage::GameOver&&steps++<10000){game->step({});hudState.observe(*game);}
  if(hudState.deaths!=unsigned(death))throw std::runtime_error("natural death count "+std::to_string(death)+" actual "+std::to_string(hudState.deaths));
  if(death==1)capture(L"-death.bmp");
  if(death<3){if(!game->retry())throw std::runtime_error("retry");hudState.observe(*game);if(hudState.deaths!=unsigned(death))throw std::runtime_error("retry incremented deaths");}
 }
 if(game->state().stage!=ki::ProgressStage::GameOver)throw std::runtime_error("natural game over");
 command(ki::PresentationCommand::ContinueGame);hudState.observe(*game);if(hudState.deaths!=3||hudState.floors[1]!=ReleaseHudState::Visited)throw std::runtime_error("continue changed death/visited");
 command(ki::PresentationCommand::NewGame);if(hudState.deaths||hudState.bonusUnlocked||hudState.floors[1]!=ReleaseHudState::Visited||hudState.floors[60]!=ReleaseHudState::Future)throw std::runtime_error("new game retained state");
 report<<"PASS three natural deaths, retries don't increment, game over Continue preserves counter/visited and new game resets.\n";
  // Real input route from F6 warp to F11, generated by bounded native search.
 auto warpPath=path.parent_path()/L"warp-6-to-11.kir";game=std::make_unique<ki::Game>(*rom,6);hudState.reset();hudState.visit(6);presentation.enter(ki::ScreenPhase::Active);applyLanguage(ki::UiLanguage::Spanish);
 capture(L"-warp-before.bmp");run(warpPath);
 if(game->state().floor!=11||hudState.floors[6]!=ReleaseHudState::Visited||hudState.floors[11]!=ReleaseHudState::Visited||hudState.floors[12]!=ReleaseHudState::Future)throw std::runtime_error("warp origin/destination status");
 for(int f=7;f<11;f++)if(hudState.floors[f]!=ReleaseHudState::Skipped)throw std::runtime_error("warp skipped state "+std::to_string(f));
 capture(L"-warp-after.bmp");
 // Preservation: same real route but prior visited/cleared HUD history seeded
 // independently; warp must never overwrite either.
 game=std::make_unique<ki::Game>(*rom,6);hudState.reset();hudState.visit(6);hudState.visit(8);hudState.clear(9);run(warpPath);
 if(hudState.floors[8]!=ReleaseHudState::Visited||hudState.floors[9]!=ReleaseHudState::Cleared||hudState.floors[7]!=ReleaseHudState::Skipped||hudState.floors[10]!=ReleaseHudState::Skipped)throw std::runtime_error("warp overwrote history");
 report<<"PASS real input warp F6->F11, skipped F7-10, visited origin/destination and future F12 exact; preserve prior visited/cleared history.\n";
// Race marker privacy: synthetic peers are only visualization fixtures; actual
 // networking is tested in the separate menu loopback run.
 game=std::make_unique<ki::Game>(*rom,1);hudState.reset();raceMode=true;racePlay.begin(*game);presentation.enter(ki::ScreenPhase::Active);applyLanguage(ki::UiLanguage::Spanish);
 ki::RacePeer a{},b{};a.id=1;a.nickname="Uno";a.online=true;a.state.floor=10;b.id=2;b.nickname="Dos";b.online=true;b.state.floor=70;racePeers={a,b};capture(L"-race-es.bmp");std::vector<uint32_t> hidden(towerFrame.data(),towerFrame.data()+480*270);
 racePeers[1].state.floor=99;checkCenter();if(!std::equal(hidden.begin(),hidden.end(),towerFrame.data()))throw std::runtime_error("hidden bonus opponent leaks position");
 applyLanguage(ki::UiLanguage::Japanese);capture(L"-race-ja.bmp");applyLanguage(ki::UiLanguage::English);capture(L"-race-en.bmp");raceMode=false;racePeers.clear();racePlay=ki::RacePlay{};
 // Isolated display preferences. No real user preference writes.
 auto prefs=path;prefs+=L"-display-fixture.txt";if(std::filesystem::exists(prefs))throw std::runtime_error("fixture exists");displayPrefsPath=prefs;internalQa=false;borderlessMaximized=false;resolutionIndex=1;saveDisplayPrefs();borderlessMaximized=true;resolutionIndex=2;loadDisplayPrefs(prefs);if(borderlessMaximized||resolutionIndex!=1)throw std::runtime_error("display persistence");internalQa=true;displayPrefsPath.clear();
 report<<"PASS hidden remote F70 and F99 identical before unlock; race roster renders three languages; isolated display preference restores normal/900p.\n";
 return floors==100?0:1;
}
int headlessPacing(const std::filesystem::path& path){
 if(std::filesystem::exists(path))throw std::runtime_error("pacing report exists");
 std::ofstream report(path);if(!report)throw std::runtime_error("pacing report failed");
 using clock=std::chrono::steady_clock;auto ms=[](clock::duration d){return std::chrono::duration<double,std::milli>(d).count();};
 const auto dt=std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(1.0/ki::TickHz));
 auto stats=[&](const char* name,std::vector<double> v){std::sort(v.begin(),v.end());report<<name<<" n="<<v.size()<<" p50_ms="<<v[v.size()/2]<<" p95_ms="<<v[(v.size()-1)*95/100]<<" p99_ms="<<v[(v.size()-1)*99/100]<<" max_ms="<<v.back()<<"\n";};
 for(bool modern:{false,true}){
  game->reset(1);presentation.enter(ki::ScreenPhase::Active);walkAccumulator=0;
  if(!composeClient(768,720))return 3;GdiFlush();
  ki::FrameWait waiter;std::vector<double> intervals,work;unsigned rendered=0,stepsTotal=0,skipped=0;
  auto last=clock::now(),next=last+dt,previous=last;double acc=0;
  while(stepsTotal<180){
   auto now=clock::now();unsigned steps=0;
   if(modern){if(now<next){waiter.until(next,false);continue;}while(now>=next&&steps<6&&stepsTotal+steps<180){++steps;next+=dt;}if(steps==6&&now>=next)next=now+dt;}
   else{acc+=std::min(0.1,std::chrono::duration<double>(now-last).count());last=now;while(acc>=1.0/ki::TickHz&&stepsTotal+steps<180){acc-=1.0/ki::TickHz;++steps;}}
   if(steps){auto begin=clock::now();for(unsigned j=0;j<steps;++j){game->step(ki::Controls{});const auto&p=game->player();renderedPose=gfx->selectPlayerPose(p.vx,p.vy,p.state,false,walkAccumulator);}if(!composeClient(768,720))return 3;GdiFlush();
    auto end=clock::now();intervals.push_back(ms(end-previous));work.push_back(ms(end-begin));previous=end;++rendered;stepsTotal+=steps;skipped+=steps-1;}
   if(!modern)Sleep(1);
  }
  report<<(modern?"modern":"baseline Sleep(1)")<<" high_resolution="<<waiter.highResolution()<<" ticks="<<stepsTotal<<" rendered="<<rendered<<" skipped_catchup="<<skipped<<" gaps_gt25ms="<<std::count_if(intervals.begin(),intervals.end(),[](double v){return v>25;})<<"\n";
  stats("interval",intervals);stats("work",work);
 }
 report<<"offscreen GDI + game step, no physical present/audio/input; wall-clock timing not display cadence proof\n";return 0;
}
int headlessRenderStress(const std::filesystem::path& path){
 if(std::filesystem::exists(path))throw std::runtime_error("stress report exists");
 std::ofstream report(path);if(!report)throw std::runtime_error("stress report failed");
 game->reset(1);presentation.enter(ki::ScreenPhase::Active);
 const std::array<std::array<int,2>,4> sizes={{{768,720},{1280,720},{1024,768},{640,480}}};
 auto verify=[&](int w,int h){
  if(!composeClient(w,h))throw std::runtime_error("off-screen composition failed");
  GdiFlush();
  const auto* out=clientFrame.data();
  int scale=std::max(1,std::min(w/W,h/H)),left=std::max(0,(w-W*scale)/2),top=std::max(0,(h-H*scale)/2);
  uint32_t rgb=pixels[0]&0x00FFFFFFu;
  size_t different=1;while(different<pixels.size()&&(pixels[different]&0x00FFFFFFu)==rgb)++different;
  if(different==pixels.size())throw std::runtime_error("uniform/black active frame");
  auto matches=[&](size_t i){size_t x=left+(i%W)*scale+scale/2,y=top+(i/W)*scale+scale/2;
   return x<size_t(w)&&y<size_t(h)&&(out[y*w+x]&0x00FFFFFFu)==(pixels[i]&0x00FFFFFFu);};
  if(!matches(0)||!matches(different))throw std::runtime_error("composited image differs from source");
 };
 verify(768,720);
 DWORD warm=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),peak=warm;
 for(int frame=0;frame<600;++frame){
  game->step(ki::Controls{});const auto& p=game->player();
  if(p.dead||game->state().stage!=ki::ProgressStage::Playing)throw std::runtime_error("stress left gameplay");
  renderedPose=gfx->selectPlayerPose(p.vx,p.vy,p.state,false,walkAccumulator);
  auto size=sizes[(frame/50)%sizes.size()];verify(size[0],size[1]);
  if(frame%50==0)peak=std::max(peak,GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS));
 }
 DWORD end=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
 if(warm&&end>warm+1)throw std::runtime_error("GDI object growth during repeated resizes");
 report<<"PASS 600 active composite frames; 0 uniform frames; source-to-client samples matched; GDI warm="<<warm<<" peak="<<peak<<" end="<<end<<"\n";
 return 0;
}
int headlessSmoke(const std::filesystem::path& path){
 if(std::filesystem::exists(path))throw std::runtime_error("smoke report exists");
 HDC dc=CreateCompatibleDC(nullptr);
 BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=W;bi.bmiHeader.biHeight=-H;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
 void* data=nullptr;HBITMAP bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&data,nullptr,0);
 if(!dc||!bitmap||!data){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);throw std::runtime_error("headless GDI target failed");}
 HGDIOBJ old=SelectObject(dc,bitmap);
 std::ofstream report(path);if(!report){SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);throw std::runtime_error("smoke report failed");}
 std::uint64_t combined=14695981039346656037ull;
 auto consume=[&](const char* kind,int index,bool intentionalFade=false){
  draw(dc);
  std::uint64_t h=14695981039346656037ull;
  for(auto v:pixels){h^=v;h*=1099511628211ull;}
  auto lo=*std::min_element(pixels.begin(),pixels.end()),hi=*std::max_element(pixels.begin(),pixels.end());
  if(lo==hi&&!intentionalFade)throw std::runtime_error(std::string("uniform rendered frame: ")+kind+" "+std::to_string(index));
  combined^=h;combined*=1099511628211ull;
  report<<kind<<","<<index<<","<<std::hex<<h<<std::dec<<"\n";
 };
 report<<"kind,floor,raw_frame_hash\n";
 presentation.enter(ki::ScreenPhase::Title);consume("title_fade",0,true);presentation.age=400;consume("title",0);
 presentation.enter(ki::ScreenPhase::TitleMenu);consume("menu",0);
 for(int n=1;n<=100;++n){
  game->reset(n);walkAccumulator=0;renderedPose=0;presentation.stageCard(false);consume("stage_card",n);
  presentation.enter(ki::ScreenPhase::Active);for(int i=0;i<8;++i)game->step(ki::Controls{false,false,true,false});
  const auto&p=game->player();renderedPose=gfx->selectPlayerPose(p.vx,p.vy,p.state,false,walkAccumulator);
  consume("gameplay",n);
 }
 for(int n=1;n<=100;++n){if(gfx->interludeScreen(n,false,0).present){game->reset(n);presentation.enter(ki::ScreenPhase::Intro);introReveal=1200;consume("intro",n);break;}}
 game->reset(100);presentation.stageCard(true);consume("retry_card",100);
 presentation.enter(ki::ScreenPhase::Death);presentation.age=42;consume("death",100);
 presentation.enter(ki::ScreenPhase::GameOver);consume("game_over",100);
 presentation.enter(ki::ScreenPhase::Clear);presentation.age=160;consume("clear",100);
 presentation.enter(ki::ScreenPhase::Campaign);campaignPageTick=512;
 for(int i=0;i<19;++i){campaignPage=i;consume("campaign",i);}
 presentation.enter(ki::ScreenPhase::Bonus);for(int i=0;i<5;++i){bonusPage=i;bonusTick=260;consume("bonus",i);}
 presentation.enter(ki::ScreenPhase::BootLogo);consume("boot",0);
 presentation.enter(ki::ScreenPhase::Opening);for(int t:{1,64,128,256,372}){presentation.age=t;consume("opening",t);}
 presentation.enter(ki::ScreenPhase::AttractNotice);presentation.age=120;consume("notice",120);
 presentation.enter(ki::ScreenPhase::AttractStory);for(int i=0;i<10;++i){attractPage=i;attractPageTick=600;consume("attract",i);}
 presentation.enter(ki::ScreenPhase::Campaign);campaignPage=-1;for(int t:{64,654,1118,1500,2000,3000}){campaignCinematicTick=t;consume("campaign_cinematic",t);}
 if(std::filesystem::exists(path.parent_path()/"prueba-muerte.flag")){
  game->reset(1);for(int i=0;i<50000&&game->state().stage==ki::ProgressStage::Playing;++i)game->step({});
  if(game->state().stage!=ki::ProgressStage::Dead)throw std::runtime_error("death fixture did not die");
  auto fp=game->fingerprint();auto active=localSkin;presentation.enter(ki::ScreenPhase::Death);
  unsigned changed=0;for(int age=1;age<=112;++age){presentation.age=age;localSkin=ki::LocalSkin{};draw(dc);auto base=pixels;localSkin=active;draw(dc);if(pixels!=base)++changed;if(game->fingerprint()!=fp)throw std::runtime_error("death skin mutated game");}
  report<<"DEATH_SKIN_CHANGED,"<<changed<<",112\n";
  if(!game->retry())throw std::runtime_error("retry fixture failed");game->step({});if(game->state().stage!=ki::ProgressStage::Playing)throw std::runtime_error("retry did not enter playing");presentation.enter(ki::ScreenPhase::Active);renderedPose=0;fp=game->fingerprint();localSkin=ki::LocalSkin{};draw(dc);auto base=pixels;localSkin=active;draw(dc);report<<"RESPAWN_SKIN_CHANGED,"<<(pixels!=base)<<",STATE,"<<(game->fingerprint()==fp)<<"\n";
 }
 report<<"PASS extended in-memory GUI frames (including intentional title fade); no sound device or visible window; aggregate "<<std::hex<<combined<<"\n";
 SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
 return 0;
}
int headlessWide(const std::filesystem::path& path){
 std::ofstream report(path);if(!report)throw std::runtime_error("wide report");unsigned pairs=0;uint64_t extra=0;
 for(int n=1;n<=100;n++){game->reset(n);presentation.enter(ki::ScreenPhase::Active);renderedPose=0;
 for(int k=0;k<8;k++){game->step({false,false,true,false});auto f=game->fingerprint();
 widePreview=false;if(!composeClient(BaseW,H))throw std::runtime_error("base compose");GdiFlush();std::vector<uint32_t> base(nativeFrame.data(),nativeFrame.data()+BaseW*H);
 widePreview=true;if(!composeClient(WideW,H))throw std::runtime_error("wide compose");GdiFlush();auto w=nativeFrame.data();
 if(W!=WideW||game->fingerprint()!=f)throw std::runtime_error("wide changed state");
 for(int y=0;y<H;y++)for(int x=0;x<BaseW;x++)if((base[y*BaseW+x]&0xffffff)!=(w[y*WideW+x+85]&0xffffff))throw std::runtime_error("central crop differs floor "+std::to_string(n));
 for(int y=0;y<H;y++)for(int x=0;x<85;x++)if((w[y*WideW+x]&0xffffff)!=(w[y*WideW]&0xffffff))++extra;
 ++pairs;}}
 report<<"PASS "<<pairs<<" actual composed frames, exact center crop and Game fingerprint; left wing nonuniform pixels "<<extra<<"\n";return extra?0:1;}
int headlessWideReplay(const std::filesystem::path& path,const std::filesystem::path& manifest){
 std::ofstream report(path);if(!report)throw std::runtime_error("report");std::ifstream csv(manifest);std::string line;std::getline(csv,line);
 auto root=manifest.parent_path().parent_path().parent_path();unsigned floors=0, samples=0;uint64_t total=0;
 while(std::getline(csv,line)){auto a=line.find(','),b=line.find(',',a+1);if(a==std::string::npos||b==std::string::npos)throw std::runtime_error("manifest row");int n=std::stoi(line.substr(0,a));auto route=root/std::filesystem::path(line.substr(a+1,b-a-1));std::ifstream in(route);std::string magic;int floor;in>>magic>>floor;
 if(magic!="KI_REPLAY_V1"||floor!=n)throw std::runtime_error("route invalid "+std::to_string(n));game=std::make_unique<ki::Game>(*rom,n);ki::Game baseline(*rom,n);presentation.enter(ki::ScreenPhase::Active);walkAccumulator=0;rewardNotice.clear();rewardText=false;int len=0,mask=0;unsigned ticks=0;bool won=false;
 while(in>>len>>mask){if(len<1||len>200000||mask<0||mask>15)throw std::runtime_error("route row");for(int i=0;i<len;i++){
 ki::Controls c{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8)};baseline.step(c);game->step(c);++ticks;++total;
 auto f=game->fingerprint();if(f!=baseline.fingerprint())throw std::runtime_error("state differed floor "+std::to_string(n));
 for(auto&e:game->events())if(e.type==ki::ProgressEventType::RegularClear||e.type==ki::ProgressEventType::CampaignCleared||e.type==ki::ProgressEventType::BonusCleared)won=true;
 auto&p=game->player();renderedPose=gfx->selectPlayerPose(p.vx,p.vy,p.state,false,walkAccumulator);
 if((ticks%30==0||ticks==1)&&game->state().stage!=ki::ProgressStage::WarpPresentation){widePreview=false;if(!composeClient(BaseW,H))throw std::runtime_error("base draw");GdiFlush();std::vector<uint32_t> base(nativeFrame.data(),nativeFrame.data()+BaseW*H);widePreview=true;if(!composeClient(WideW,H))throw std::runtime_error("wide draw");GdiFlush();auto w=nativeFrame.data();if(game->fingerprint()!=f||W!=WideW)throw std::runtime_error("wide mutated");
 for(int y=0;y<H;y++)for(int x=0;x<BaseW;x++)if((base[y*BaseW+x]&0xffffff)!=(w[y*WideW+x+85]&0xffffff))throw std::runtime_error("crop mismatch floor "+std::to_string(n)+" tick "+std::to_string(ticks));++samples;}
 }}
 if(!won)throw std::runtime_error("did not clear floor "+std::to_string(n));++floors;report<<n<<","<<ticks<<","<<samples<<std::endl;
 }
 report<<"PASS "<<floors<<" floors, "<<total<<" steps, "<<samples<<" full frame pairs; exact center crop and fingerprint."<<std::endl;return floors==100?0:1;
}
int headlessWingAudio(const std::filesystem::path& path,const std::filesystem::path& replay,const std::vector<uint8_t>& bytes){
 std::ofstream report(path);if(!report)throw std::runtime_error("Wing report");
 // Load only user-owned ROM data in existing driver; no Wave device, tick/render,
 // PCM, capture, extraction or export. This test observes event selectors only.
 if(!audio.load_rom(bytes))throw std::runtime_error("local ROM audio load");
 audioReady=true;
 for(bool race:{false,true}){
  std::ifstream in(replay);std::string magic;int floor=0;in>>magic>>floor;
  if(magic!="KI_REPLAY_V1"||floor!=14)throw std::runtime_error("Wing replay");
  game=std::make_unique<ki::Game>(*rom,floor);ki::Game baseline(*rom,floor);
  audio.stop();startMusic();auto initial=audio.music_id();if(!initial||initial==6)throw std::runtime_error("floor BGM");
  // Other item uses chest SFX without music change.
  treasureAudio({ki::ProgressEventType::TreasureOpened,1,static_cast<int>(ki::Treasure::Gift)});
  if(audio.music_id()!=initial||audio.sfx_id(0)!=3)throw std::runtime_error("non-Wing changed BGM");
  audio.stop();startMusic();
  int len=0,mask=0,frames=0,wing=0,clears=0;
  while(in>>len>>mask){
   if(len<1||len>10000||mask<0||mask>15)throw std::runtime_error("Wing route row");
   for(int i=0;i<len;i++){
    int oldState=game->player().state,oldVY=game->player().vy,oldLives=game->state().lives;bool oldGrounded=game->player().grounded;
    ki::Controls c{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8)};
    game->step(c);baseline.step(c);++frames;audio.play_sfx(0,0);if(race)raceAudioEvents(oldState,oldVY,oldLives,oldGrounded);
    else {bool continued=false;for(auto&e:game->events()){lifeAudio(e,oldLives,continued);
      if(e.type==ki::ProgressEventType::FloorStarted)audio.stop();
      else if(e.type==ki::ProgressEventType::TreasureOpened)treasureAudio(e);
      else if(e.type==ki::ProgressEventType::RegularClear||e.type==ki::ProgressEventType::CampaignCleared)audio.stop();
      else if(e.type==ki::ProgressEventType::WarpStarted){audio.stop();audio.play_music(5);}
      else if(e.type==ki::ProgressEventType::PlayerDied){audio.stop();audio.play_sfx(2,3);} }} for(auto&e:game->events()){
     if(e.type==ki::ProgressEventType::TreasureOpened&&e.detail==static_cast<int>(ki::Treasure::Wing)){
      ++wing;if(audio.music_id()!=6||audio.sfx_id(0)!=0||!game->state().effects.wing)throw std::runtime_error("Wing selector/effect");
     }
     if(e.type==ki::ProgressEventType::RegularClear){++clears;if(audio.music_id()!=0)throw std::runtime_error("Wing BGM after clear");}
    }
    if(audio.faulted()||game->fingerprint()!=baseline.fingerprint())throw std::runtime_error("Wing audio/game invariant");
   }
  }
  if(!wing||!clears)throw std::runtime_error("Wing pickup/clear missing");
  audio.stop();game=std::make_unique<ki::Game>(*rom,15);startMusic();
  if(!audio.music_id()||audio.music_id()==6||game->state().effects.wing)throw std::runtime_error("new floor Wing reset");
  report<<"PASS "<<(race?"race":"solo")<<" F14 "<<frames<<" input frames; Wing events="<<wing<<", clear="<<clears<<"; selector 6 with no generic chest SFX, ordinary item unchanged, next floor normal BGM, unchanged game fingerprint.\n";
 }
  // Selectors from original: life gain versus death/continue, head/lateral, pause.
 audio.stop();int lives=3;bool continued=false;
 treasureAudio({ki::ProgressEventType::TreasureOpened,0,static_cast<int>(ki::Treasure::Life)});
 if(audio.sfx_id(0)!=0)throw std::runtime_error("Life chest generic sound");
 lifeAudio({ki::ProgressEventType::LifeChanged,4,0},lives,continued);
 if(audio.sfx_id(0)!=10||lives!=4)throw std::runtime_error("Life gain selector");
 audio.stop();lifeAudio({ki::ProgressEventType::LifeChanged,3,0},lives,continued);
 if(audio.sfx_id(0)!=0)throw std::runtime_error("Life loss played gain sound");
 lifeAudio({ki::ProgressEventType::ContinueStarted,14,0},lives,continued);
 lifeAudio({ki::ProgressEventType::LifeChanged,5,0},lives,continued);
 if(audio.sfx_id(0)!=0)throw std::runtime_error("Continue played gain sound");
 audio.stop();bumpAudio(0,0x10);if(audio.sfx_id(1)!=1)throw std::runtime_error("head selector");
 audio.stop();bumpAudio(0,0x20);if(audio.sfx_id(1)!=2)throw std::runtime_error("left selector");
 audio.stop();bumpAudio(0,0x40);if(audio.sfx_id(1)!=2)throw std::runtime_error("right selector");
 audio.stop();raceMode=false;presentation.enter(ki::ScreenPhase::Active);paused=false;handleKey(VK_RETURN);
 if(!paused||audio.sfx_id(0)!=8)throw std::runtime_error("pause selector");audio.play_sfx(0,0);handleKey(VK_RETURN);
 if(paused||audio.sfx_id(0)!=8)throw std::runtime_error("resume selector");
 audio.stop();
 static_assert(barrierPalette(false,0)==0&&barrierPalette(false,1)==0&&barrierPalette(true,0)==0&&barrierPalette(true,1)==2);
 for(int pose=0;pose<22;++pose){auto a=gfx->playerPose(pose,barrierPalette(false,1));auto b=gfx->playerPose(pose,barrierPalette(true,0));auto c=gfx->playerPose(pose,barrierPalette(true,1));auto d=gfx->playerPose(pose,barrierPalette(false,3));
 for(size_t i=0;i<a.pieces.size();++i)if(a.pieces[i].attributes!=b.pieces[i].attributes||a.pieces[i].attributes!=d.pieces[i].attributes||c.pieces[i].attributes!=(a.pieces[i].attributes|2)||c.pieces[i].tile!=a.pieces[i].tile)throw std::runtime_error("Barrier palette invariant");}
 report<<"PASS life gain ID10, loss/continue silent; head1 / sides2; pause/resume8; barrier palette 0/2 all 22 poses, no tile modification.\n";
 audio.stop();audioReady=false;
 report<<"Selector-only verification: no audio rendering, playback or export.\n";return 0;
}
int headlessGlobalUi(const std::filesystem::path& path){
 std::ofstream report(path);if(!report)throw std::runtime_error("global UI report");
 std::set<wchar_t> kana;
 for(const auto&e:ki::uiCatalog)for(wchar_t ch:e.ja)if(ch>=0x3000&&ch<=0x9fff)kana.insert(ch);
 for(auto ch:kana){unsigned ink=0;for(int y=0;y<8;y++)for(int x=0;x<8;x++)ink+=ki::menuInk(*gfx,ch,x,y);
  if(!ink||ink>=56)throw std::runtime_error("Missing/invalid Japanese glyph "+std::to_string(unsigned(ch)));
 }
 report<<"PASS "<<kana.size()<<" Japanese glyphs with actual MS Gothic bitmap ink; "<<std::size(ki::uiCatalog)<<" catalog entries.\n";
 auto original=game->fingerprint();std::vector<uint64_t> ja,es,en;
 auto capture=[&](std::wstring_view code,std::wstring_view page,std::vector<uint64_t>& hashes){
  if(!composeClient(BaseW,H))throw std::runtime_error("global UI compose");GdiFlush();
  auto dst=path;dst+=L"-"+std::wstring(code)+L"-"+std::wstring(page)+L".bmp";
  std::ofstream f(dst,std::ios::binary);BITMAPFILEHEADER bh{};BITMAPINFOHEADER bi{};bh.bfType=0x4d42;bh.bfOffBits=sizeof(bh)+sizeof(bi);bi.biSize=sizeof(bi);bi.biWidth=W;bi.biHeight=-H;bi.biPlanes=1;bi.biBitCount=32;bi.biCompression=BI_RGB;bi.biSizeImage=W*H*4;bh.bfSize=bh.bfOffBits+bi.biSizeImage;
  f.write(reinterpret_cast<const char*>(&bh),sizeof(bh));f.write(reinterpret_cast<const char*>(&bi),sizeof(bi));f.write(reinterpret_cast<const char*>(nativeFrame.data()),bi.biSizeImage);if(!f)throw std::runtime_error("capture");uint64_t h=14695981039346656037ull;for(int i=0;i<W*H;i++){h^=nativeFrame.data()[i]&0xffffff;h*=1099511628211ull;}hashes.push_back(h);
 };
 for(auto lang:{ki::UiLanguage::English,ki::UiLanguage::Spanish,ki::UiLanguage::Japanese}){
  applyLanguage(lang);auto &hashes=ki::englishUi()?en:spanishText?es:ja;auto code=ki::englishUi()?L"en":spanishText?L"es":L"ja";
  raceMode=false;raceAbort=false;homeMenu();capture(code,L"home",hashes);
  shellPage=ShellPage::Options;shellIndex=2;capture(code,L"options",hashes);
  openMultiplayer();capture(code,L"multiplayer",hashes);
  multiplayerMenu.accept();capture(code,L"host",hashes);
  multiplayerMenu.back();multiplayerMenu.down();multiplayerMenu.accept();capture(code,L"join",hashes);
  // Show an error using only synthetic local input validation, no network.
  for(int i=0;i<4;i++)multiplayerMenu.down();multiplayerMenu.accept();capture(code,L"invalid",hashes);
  multiplayerMenu.close();shellPage=ShellPage::None;raceMode=true;raceHost=true;capture(code,L"lobby",hashes);
  raceAbort=true;capture(code,L"aborted",hashes);raceMode=false;raceAbort=false;
  presentation.enter(ki::ScreenPhase::Title);notice(L"Texto premios activado");capture(code,L"notice",hashes);noticeTicks=0;
  presentation.enter(ki::ScreenPhase::Active);remapActive=true;capture(code,L"controller",hashes);remapActive=false;
    presentation.enter(ki::ScreenPhase::Active);shellPage=ShellPage::None;paused=false;handleKey(VK_TAB);
  if(shellPage!=ShellPage::Pause||!paused)throw std::runtime_error("Select pause");
  capture(code,L"pause",hashes);auto frozen=game->fingerprint();auto clockBefore=game->state().remainingTime;for(int i=0;i<20;i++)simulate();if(game->fingerprint()!=frozen||game->state().remainingTime!=clockBefore)throw std::runtime_error("pause advanced game");
  handleKey(VK_DOWN);handleKey(VK_RETURN);if(shellPage!=ShellPage::Options||!paused)throw std::runtime_error("pause options");capture(code,L"pause-options",hashes);
  handleKey(VK_ESCAPE);if(shellPage!=ShellPage::Pause||shellIndex!=1)throw std::runtime_error("return pause");
  handleKey(VK_DOWN);handleKey(VK_RETURN);if(shellPage!=ShellPage::PauseConfirm||shellIndex!=0)throw std::runtime_error("pause confirm default");
  capture(code,L"pause-confirm",hashes);handleKey(VK_ESCAPE);handleKey(VK_ESCAPE);if(paused||shellPage!=ShellPage::None)throw std::runtime_error("resume");
  presentation.enter(ki::ScreenPhase::Title);homeMenu();
 }
 if(ja.size()!=es.size()||ja.size()!=en.size()||ja.empty())throw std::runtime_error("global capture count");
 for(unsigned i=0;i<ja.size();i++)if(ja[i]==es[i]||ja[i]==en[i]||es[i]==en[i])throw std::runtime_error("language identical screen "+std::to_string(i));
 if(game->fingerprint()!=original)throw std::runtime_error("UI mutation");
 // Real normal-mode input branch: debug keys are inert, no diagnostic log path.
 internalQa=false;auto old=game->fingerprint();handleKey(VK_F1);handleKey(VK_F2);handleKey(VK_F3);handleKey(VK_F9);
 if(deathDiagnostic.enabled()||game->fingerprint()!=old||debugWing)throw std::runtime_error("release debug key changed state");
  internalQa=true;
 shellPage=ShellPage::None;presentation.enter(ki::ScreenPhase::Active);auto audioHotkeyState=game->fingerprint();handleKey(VK_F6);if(controlNotice!=L"AUDIO NES ORIGINAL")throw std::runtime_error("old audio key not fixed");handleKey(VK_F7);if(controlNotice!=L"AUDIO NES ORIGINAL"||game->fingerprint()!=audioHotkeyState)throw std::runtime_error("old audio key changed gameplay");noticeTicks=0;
 report<<"PASS legacy chip hotkeys only notify original NES, no state change; 7-option menu.\n";
  auto isolated=path;isolated+=L"-prefs-fixture.txt";
 if(std::filesystem::exists(isolated))throw std::runtime_error("fixture preference exists");
 languagePath=isolated;internalQa=false;applyLanguage(ki::UiLanguage::Japanese);loadLanguage(isolated);if(!ki::englishUi())throw std::runtime_error("English clean preference default");applyLanguage(ki::UiLanguage::Spanish);saveLanguage();
 applyLanguage(ki::UiLanguage::Japanese);loadLanguage(isolated);
 if(!spanishText)throw std::runtime_error("Spanish choice not persisted");
 applyLanguage(ki::UiLanguage::Japanese);saveLanguage();applyLanguage(ki::UiLanguage::Spanish);loadLanguage(isolated);
 if(!ki::japaneseUi())throw std::runtime_error("Japanese choice not persisted");applyLanguage(ki::UiLanguage::English);saveLanguage();applyLanguage(ki::UiLanguage::Japanese);loadLanguage(isolated);if(!ki::englishUi())throw std::runtime_error("English choice not persisted");
 internalQa=true;languagePath.clear();
 report<<"PASS "<<ja.size()<<" screens in each language, distinct actual raster, unchanged game; Select freeze 20 simulation calls, release F1-F3/F9 inert. No network, no player preferences written.\n";
 report<<"PASS isolated language preference: EN clean default, explicit ES/JA/EN restored on load.\n";
 // Actual Select menu confirmation defaults to NO. Choosing YES returns
 // to title without silently restarting or making an active run a Continue.
 presentation.enter(ki::ScreenPhase::Active);shellPage=ShellPage::None;paused=false;handleKey(VK_TAB);handleKey(VK_DOWN);handleKey(VK_DOWN);handleKey(VK_RETURN);
 if(shellPage!=ShellPage::PauseConfirm||shellIndex!=0||!paused)throw std::runtime_error("leave confirmation default");
 handleKey(VK_RETURN);if(shellPage!=ShellPage::Pause||!paused)throw std::runtime_error("leave default NO");
 handleKey(VK_RETURN);if(shellPage!=ShellPage::PauseConfirm)throw std::runtime_error("leave confirmation reentry");
 handleKey(VK_DOWN);handleKey(VK_RETURN);
 if(shellPage!=ShellPage::Home||paused||presentation.phase!=ki::ScreenPhase::Title||presentation.resumeAvailable)throw std::runtime_error("confirmed return title");
 report<<"PASS explicit NO keeps paused run; YES returns to title without false Continue.\n";
 return 0;
}
int headlessLocalization(const std::filesystem::path& path){
 if(std::filesystem::exists(path))throw std::runtime_error("localization report exists");
 std::ofstream report(path);if(!report)throw std::runtime_error("localization report failed");
 int scenes=0,frames=0;bool englishCheck=false;std::set<std::pair<int,int>> seen;
 auto check=[&](ki::TextScene sc,int index,const ki::PresentationFrame& frame,const ki::PresentationFrame& empty,const ki::PresentationFrame& full,bool mustChange){
  auto t=englishCheck?ki::englishMessage(sc,index):ki::spanishMessage(sc,index);if(!t||!ki::textFits(*t))throw std::runtime_error("missing or oversized translation "+std::to_string(int(sc))+":"+std::to_string(index));
  std::vector<uint32_t> orig(BaseW*H);
  auto pal=gfx->palette(frame.screen.paletteIndex);
  for(int y=0;y<H;y++)for(int x=0;x<BaseW;x++)orig[y*BaseW+x]=gfx->presentationPixel(frame,pal,x,y);
  if(englishCheck)for(auto& line:t->lines)for(wchar_t c:line)if(c!=L' '){unsigned ink=0;for(int y=0;y<8;y++)for(int x=0;x<8;x++)ink+=ki::menuInk(*gfx,c,x,y);if(!ink)throw std::runtime_error("English glyph missing "+std::to_string(unsigned(c)));}
  auto es=orig;auto fp=game->fingerprint();
  ki::translatedDialogue(es.data(),BaseW,H,*gfx,frame,empty,full,*t);
  if(game->fingerprint()!=fp)throw std::runtime_error("translation mutated game");
  if(mustChange&&es==orig)throw std::runtime_error("translation did not render");
  if(mustChange&&englishCheck&&((sc==ki::TextScene::Attract&&index==0)||(sc==ki::TextScene::Interlude&&index==1)||(sc==ki::TextScene::Warp&&index==6))){
   const wchar_t* suffix=sc==ki::TextScene::Attract?L"-en-story.bmp":sc==ki::TextScene::Interlude?L"-en-floor-dialogue.bmp":L"-en-warp-dialogue.bmp";
   auto file=path;file+=suffix;std::ofstream img(file,std::ios::binary);BITMAPFILEHEADER bh{};BITMAPINFOHEADER bi{};bh.bfType=0x4d42;bh.bfOffBits=sizeof(bh)+sizeof(bi);bi.biSize=sizeof(bi);bi.biWidth=BaseW;bi.biHeight=-H;bi.biPlanes=1;bi.biBitCount=32;bi.biCompression=BI_RGB;bi.biSizeImage=BaseW*H*4;bh.bfSize=bh.bfOffBits+bi.biSizeImage;img.write((const char*)&bh,sizeof(bh));img.write((const char*)&bi,sizeof(bi));img.write((const char*)es.data(),bi.biSizeImage);if(!img)throw std::runtime_error("narrative capture");
  }
  if(!mustChange&&es!=orig)throw std::runtime_error("premature text");
  if(seen.insert({int(sc),index}).second)++scenes;++frames;
 };
 for(bool en:{false,true}){englishCheck=en;scenes=frames=0;seen.clear();
 for(int i=0;i<10;i++){auto e=gfx->attractStoryPage(i,0),f=gfx->attractStoryPage(i,-1);check(ki::TextScene::Attract,i,e,e,f,false);check(ki::TextScene::Attract,i,f,e,f,true);}
 for(int i=0;i<5;i++){auto e=gfx->campaignDialogue(i,0),f=gfx->campaignDialogue(i,-1);check(ki::TextScene::Dialogue,i,e,e,f,false);check(ki::TextScene::Dialogue,i,f,e,f,true);}
 for(int floor=1;floor<=100;floor++)for(bool warp:{false,true}){auto e=gfx->interludeScreen(floor,warp,0);if(!e.present)continue;
  auto f=gfx->interludeScreen(floor,warp,-1);auto sc=warp?ki::TextScene::Warp:ki::TextScene::Interlude;check(sc,floor,e,e,f,false);check(sc,floor,f,e,f,true);
 }
 report<<"PASS "<<(en?"EN":"ES")<<" "<<scenes<<" dynamic messages, "<<frames<<" initial and full frame assertions; no premature text or state mutation.\n";
 if(scenes!=53)throw std::runtime_error("unexpected scene count");}
 // All static text cards: translated English and Spanish differ (except
 // unaltered logo/art cards). Original Japanese raster is untouched.
 int cards=0;
 auto cardCheck=[&](const ki::StaticScreen& screen,ki::TextScene sc,int index,int lives=3,int time=50,int bonus=2){
  std::vector<uint32_t> raw(BaseW*H);auto pal=gfx->palette(screen.paletteIndex);for(int y=0;y<H;y++)for(int x=0;x<BaseW;x++)raw[y*BaseW+x]=gfx->screenPixel(screen,pal,x,y);
  auto es=raw,en=raw;auto state=game->fingerprint();ki::spanishCard(es.data(),BaseW,H,*gfx,sc,index,lives,time,bonus);ki::englishCard(en.data(),BaseW,H,*gfx,sc,index,lives,time,bonus);
  if(en==es||game->fingerprint()!=state)throw std::runtime_error("static translation invariant "+std::to_string(int(sc))+":"+std::to_string(index));
  ++cards;
 };
 cardCheck(gfx->attractNotice(120),ki::TextScene::Notice,0);
 cardCheck(gfx->titleScreen(true,false),ki::TextScene::Title,0);cardCheck(gfx->titleScreen(true,true),ki::TextScene::Title,1);
 cardCheck(gfx->stageCard(14,3,0),ki::TextScene::Stage,14);
 cardCheck(gfx->retryCard(14,2,60,0),ki::TextScene::Retry,14);
 cardCheck(gfx->floorClearCard(14,5,0,false,20),ki::TextScene::Clear,14);
 for(int i=0;i<4;i++)cardCheck(gfx->endingCard(i),ki::TextScene::EndingCard,i);
 for(int i=0;i<12;i++)cardCheck(gfx->campaignEndingCard(i),ki::TextScene::CampaignCard,i);
 {auto f=gfx->gameOverScreen(14,0);cardCheck(f.screen,ki::TextScene::GameOver,14);}
 report<<"PASS "<<cards<<" static EN/ES cards differ, game unchanged; JP source path retained.\n";
 applyLanguage(ki::UiLanguage::English);
 // Use real entry point to check language selection and unchanged default.
 presentation.enter(ki::ScreenPhase::Title);auto fp=game->fingerprint();handleKey(VK_RETURN);handleKey(VK_DOWN);handleKey(VK_RETURN);
 for(int i=0;i<2;i++)handleKey(VK_DOWN);handleKey(VK_RETURN);if(!spanishText)throw std::runtime_error("language option failed ES");handleKey(VK_RETURN);if(!ki::japaneseUi())throw std::runtime_error("language option failed JA");handleKey(VK_RETURN);if(!ki::englishUi())throw std::runtime_error("language option failed EN");
 handleKey(VK_ESCAPE);handleKey(VK_RETURN);if(game->fingerprint()!=fp)throw std::runtime_error("menu changed game");
 report<<"PASS actual title menu EN -> ES -> JA -> EN.\n";
 return 0;
}
int headlessMenu(const std::filesystem::path& path){
 if(std::filesystem::exists(path))throw std::runtime_error("menu report exists");
 using clock=std::chrono::steady_clock;
 std::ofstream report(path);if(!report)throw std::runtime_error("menu report failed");
 auto saveLocal=[&](const wchar_t* suffix){GdiFlush();auto bpath=path;bpath+=suffix;std::ofstream img(bpath,std::ios::binary);
  BITMAPFILEHEADER bh{};BITMAPINFOHEADER bi{};bh.bfType=0x4d42;bh.bfOffBits=sizeof(bh)+sizeof(bi);bi.biSize=sizeof(bi);bi.biWidth=W;bi.biHeight=-H;bi.biPlanes=1;bi.biBitCount=32;bi.biCompression=BI_RGB;bi.biSizeImage=W*H*4;bh.bfSize=bh.bfOffBits+bi.biSizeImage;
  img.write(reinterpret_cast<const char*>(&bh),sizeof(bh));img.write(reinterpret_cast<const char*>(&bi),sizeof(bi));img.write(reinterpret_cast<const char*>(nativeFrame.data()),bi.biSizeImage);if(!img)throw std::runtime_error("local screenshot failed");};
 for(wchar_t ch:L"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"){if(!ch)break;unsigned ink=0;for(int y=0;y<8;y++)for(int x=0;x<8;x++)ink+=ki::menuInk(*gfx,ch,x,y);if(!ink)throw std::runtime_error("missing original glyph");}

 presentation.enter(ki::ScreenPhase::Title);auto original=game->fingerprint();
 handleKey(VK_RETURN);if(shellPage!=ShellPage::Home)throw std::runtime_error("title menu entry");
 if(!composeClient(W,H))throw std::runtime_error("menu render");saveLocal(L"-home.bmp");
 handleKey(VK_RETURN);if(shellPage!=ShellPage::Profiles)throw std::runtime_error("profile entry");handleKey(VK_RETURN);if(shellPage!=ShellPage::ProfileActions)throw std::runtime_error("profile actions");handleKey(VK_ESCAPE);handleKey(VK_ESCAPE);if(shellPage!=ShellPage::Home)throw std::runtime_error("solo menu back");
 handleKey(VK_DOWN);handleKey(VK_RETURN);if(shellPage!=ShellPage::Options)throw std::runtime_error("options entry");
 if(!composeClient(W,H))throw std::runtime_error("options render");saveLocal(L"-options.bmp");
 handleKey(VK_DOWN);handleKey(VK_RETURN);
 if(borderlessMaximized)throw std::runtime_error("window mode option not selected");if(shareSkin)throw std::runtime_error("skin sharing not default off");handleKey(VK_DOWN);handleKey(VK_DOWN);handleKey(VK_RETURN);if(!shareSkin)throw std::runtime_error("skin share consent option failed");auto savedSkin=localSkin;std::vector<uint8_t> synthetic(12+22*16*16*4);synthetic[0]='K';synthetic[1]='I';synthetic[2]='S';synthetic[3]='1';synthetic[4]=16;synthetic[5]=8;synthetic[6]=16;synthetic[8]=1;synthetic[12]=200;synthetic[15]=255;if(!localSkin.loadBytes(synthetic))throw std::runtime_error("skin menu fixture");

 handleKey(VK_ESCAPE);if(shellPage!=ShellPage::Home)throw std::runtime_error("options back");
 handleKey(VK_DOWN);handleKey(VK_DOWN);handleKey(VK_RETURN);
 if(shellPage!=ShellPage::Multiplayer)throw std::runtime_error("multiplayer entry");
 handleKey(VK_RETURN); // Create
 handleKey(VK_DOWN);handleKey(VK_RETURN);for(int i=0;i<5;i++)handleKey(VK_BACK);menuText("25317");handleKey(VK_RETURN);
 handleKey(VK_DOWN);handleKey(VK_DOWN);handleKey(VK_RETURN);menuText("MenuHost");handleKey(VK_RETURN);handleKey(VK_DOWN);
 if(!composeClient(W,H))throw std::runtime_error("host form render");saveLocal(L"-multiplayer.bmp");
 handleKey(VK_RETURN);
 if(!raceMode||!raceHost||!raceNet.connected())throw std::runtime_error("menu host could not bind loopback");
 if(!composeClient(RaceW*2,RaceH*2)||W!=BaseW)throw std::runtime_error("lobby must use original raster");
 ki::RaceNet guest;if(!guest.join("127.0.0.1",25317,"","MenuGuest"))throw std::runtime_error("fixture guest failed");
 auto pump=[&](ki::RaceNet& peer,auto predicate){auto end=clock::now()+std::chrono::seconds(5);while(clock::now()<end){raceNet.poll();peer.poll();if(predicate())return true;Sleep(2);}return false;};
 if(!pump(guest,[&]{return raceNet.peers().size()==2&&guest.peers().size()==2;}))throw std::runtime_error("host roster");if(!pump(guest,[&]{auto skin=guest.remoteSkin(raceNet.localId());return skin&&*skin==synthetic;}))throw std::runtime_error("consenting local skin not sent via actual menu");
 if(!guest.setLocalSkin(synthetic)||!pump(guest,[&]{auto skin=raceNet.remoteSkin(guest.localId());return skin&&*skin==synthetic;}))throw std::runtime_error("guest skin not received");refreshRemoteSkins();if(remoteSkins[guest.localId()].canonicalBytes()!=synthetic)throw std::runtime_error("remote skin did not reach renderer cache");
 report<<"PASS explicit option consent, real localhost skin exchange and renderer cache.\n";

 auto roster=raceNet.peers();if(!std::any_of(roster.begin(),roster.end(),[](const auto&r){return r.nickname=="MenuGuest";}))throw std::runtime_error("nickname roster");
 handleKey(VK_RETURN);if(!pump(guest,[&]{return raceNet.started()&&guest.started();}))throw std::runtime_error("host countdown");
 simulateRace();if(!racePlay.started())throw std::runtime_error("race start not installed");
 auto raceTick=game->tick();handleKey(VK_TAB);if(shellPage!=ShellPage::RaceLeave||paused||shellIndex!=0)throw std::runtime_error("race leave default");
 for(int i=0;i<8;i++){simulateRace();guest.poll();}
 if(game->tick()<=raceTick||paused)throw std::runtime_error("race menu paused timed game");
 handleKey(VK_ESCAPE);if(shellPage!=ShellPage::None||!raceMode)throw std::runtime_error("race cancel failed");
 report<<"PASS live localhost race continues eight ticks under Select confirmation; cancel resumes controls, explicit leave only.\n";
 handleKey(VK_ESCAPE);if(shellPage==ShellPage::RaceLeave){handleKey(VK_DOWN);handleKey(VK_RETURN);}guest.close();if(raceMode||shellPage!=ShellPage::Multiplayer||game->fingerprint()!=original||borderlessMaximized)throw std::runtime_error("race return/solo state or lost view preference");if(!remoteSkins[2].canonicalBytes().empty())throw std::runtime_error("remote skin cache not cleared");shareSkin=false;localSkin=savedSkin;
 ki::RaceNet external;if(!external.host("127.0.0.1",25318,"","OtherHost"))throw std::runtime_error("fixture host");
 handleKey(VK_DOWN);handleKey(VK_RETURN); // Join
 handleKey(VK_RETURN);menuText("localhost");handleKey(VK_RETURN);
 handleKey(VK_DOWN);handleKey(VK_RETURN);for(int i=0;i<5;i++)handleKey(VK_BACK);menuText("25318");handleKey(VK_RETURN);
 handleKey(VK_DOWN);handleKey(VK_RETURN);menuText("MenuCode123");handleKey(VK_RETURN);
 // DNS requires code; restart fixture host with matching code before join.
 external.close();if(!external.host("127.0.0.1",25318,"MenuCode123","OtherHost"))throw std::runtime_error("fixture code host");
 handleKey(VK_DOWN);handleKey(VK_RETURN);menuText("MenuClient");handleKey(VK_RETURN);handleKey(VK_DOWN);handleKey(VK_RETURN);
 if(!raceMode||raceHost||!pump(external,[&]{return raceNet.connected()&&raceNet.peers().size()==2;}))throw std::runtime_error("guest form connection");
 roster=raceNet.peers();if(!std::any_of(roster.begin(),roster.end(),[](const auto&r){return r.nickname=="OtherHost";}))throw std::runtime_error("host nickname");
 handleKey(VK_ESCAPE);if(shellPage==ShellPage::RaceLeave){handleKey(VK_DOWN);handleKey(VK_RETURN);}external.close();
 if(raceMode||shellPage!=ShellPage::Multiplayer||game->fingerprint()!=original)throw std::runtime_error("guest return/solo state");
 report<<"PASS title PLAY original menu, options path preserved; Create/Join typed fields -> real local v4 sockets; nickname roster, countdown, Esc return, solo fingerprint exact; window preference preserved and lobby original.\n";return 0;
}
int headlessRaceRender(const std::filesystem::path& path){
 if(std::filesystem::exists(path))throw std::runtime_error("race report exists");
 std::ofstream report(path);if(!report)throw std::runtime_error("race report failed");
 raceMode=true;racePlay.begin(*game);presentation.enter(ki::ScreenPhase::Active);
 updateRaceSnapshot();const auto fp=game->fingerprint();
 auto hash=[&](){
  if(!composeClient(RaceW*2,RaceH*2))throw std::runtime_error("race composite");
  GdiFlush();const auto* composed=clientFrame.data();const auto* native=nativeFrame.data();
  if(W!=WideW)throw std::runtime_error("race must use actual panorama");
  for(int y=0;y<H;y++)for(int x=0;x<W;x++)if(!ki::hudContains(x,y,raceNet.elapsedMs()))for(int dy=0;dy<2;dy++)for(int dx=0;dx<2;dx++)
   if((composed[(y*2+dy)*(RaceW*2)+x*2+dx]&0xffffffu)!=(native[y*W+x]&0xffffffu))throw std::runtime_error("race HUD altered pixels outside overlay");
  uint64_t h=14695981039346656037ull;auto* data=nativeFrame.data();for(int i=0;i<W*H;++i){h^=data[i]&0xffffffu;h*=1099511628211ull;}return h;
 };
 auto baseline=hash();
 ki::RacePeer fixturePeer{};fixturePeer.id=2;fixturePeer.nickname="RivalUno";fixturePeer.online=true;racePeers={fixturePeer};
 auto x=ki::pixel(game->player().x),y=ki::pixel(game->player().y);
 ghosts[2].update(true,2,x+32,y,0);auto hidden=hash();
 ghosts[2].update(true,1,x+32,y,0);auto shown=hash();
 racePeers[0].nickname="RivalDos";auto renamed=hash();if(shown==renamed)throw std::runtime_error("ghost nickname not drawn");
 ghosts[2].update(false,0,0,0,0);auto disconnected=hash();
 if(baseline!=hidden||baseline==shown||baseline!=disconnected||game->fingerprint()!=fp)throw std::runtime_error("ghost visibility or game invariant");
 report<<"PASS same-floor ghost modifies pixels, different-floor/offline invisible, local game fingerprint untouched.\n";
 report<<std::hex<<baseline<<" "<<hidden<<" "<<shown<<" "<<disconnected<<"\n";
 report<<"PASS changing remote nickname changes ghost label pixels, no game mutation.\n";
 report<<"PASS panorama raster exact outside two translucent overlays at 2x.\n";
 std::vector<uint8_t> testSkin(12+22*16*16*4);testSkin[0]='K';testSkin[1]='I';testSkin[2]='S';testSkin[3]='1';testSkin[4]=16;testSkin[5]=8;testSkin[6]=16;testSkin[8]=1;
 for(unsigned i=0;i<16*16;++i){testSkin[12+4*i]=250;testSkin[12+4*i+1]=30;testSkin[12+4*i+2]=175;testSkin[12+4*i+3]=255;}
 if(!remoteSkins[2].loadBytes(testSkin))throw std::runtime_error("synthetic remote skin invalid");ghosts[2].update(true,1,x+32,y,0);auto withSkin=hash();if(withSkin==renamed)throw std::runtime_error("remote skin not visual");
 ghosts[2].update(true,2,x+32,y,0);if(hash()!=baseline)throw std::runtime_error("skin visible off floor");ghosts[2].update(false,0,0,0,0);if(hash()!=baseline||game->fingerprint()!=fp)throw std::runtime_error("skin disconnect mutated state");
 remoteSkins[2]=ki::LocalSkin{};report<<"PASS synthetic remote RGBA, no off-floor or offline visibility, game state untouched.\n";

 // Test remote ghost in the right wing, entirely outside the original viewport.
 std::vector<uint32_t> before(nativeFrame.data(),nativeFrame.data()+W*H);
 ghosts[2].update(true,1,game->cameraX()-8+BaseW+24,y,0);hash();
 unsigned wingChanged=0,centerChanged=0;
 for(int yy=0;yy<H;yy++)for(int xx=0;xx<W;xx++)if((before[yy*W+xx]&0xffffffu)!=(nativeFrame.data()[yy*W+xx]&0xffffffu)){
  if(xx>=renderShift()+BaseW)++wingChanged;else if(xx>=renderShift())++centerChanged;
 }
 if(!wingChanged||centerChanged)throw std::runtime_error("panorama ghost/label position");
 ghosts[2].update(false,0,0,0,0);hash();
 report<<"PASS ghost and nickname in right wing without central changes; pixels "<<std::dec<<wingChanged<<"\n";
 // Same central camera and pixels as the original solo frame (without overlays).
 raceMode=false;widePreview=false;if(!composeClient(BaseW,H))throw std::runtime_error("base camera render");
 GdiFlush();
 std::vector<uint32_t> center(nativeFrame.data(),nativeFrame.data()+BaseW*H);
 raceMode=true;hash();
 for(int yy=0;yy<H;yy++)for(int xx=0;xx<BaseW;xx++)if((center[yy*BaseW+xx]&0xffffffu)!=(nativeFrame.data()[yy*W+xx+renderShift()]&0xffffffu))throw std::runtime_error("original central gameplay differs");
 report<<"PASS original center/camera exact; game fingerprint unchanged.\n";
 const std::vector<std::string> names={"KiCampeona12","RivalVerde","Kirk","Mona"};
 for(int count=2;count<=4;count++){
  std::vector<ki::RacePeer> fixture;
  for(int i=0;i<count;i++){ki::RacePeer r{};r.id=i+1;r.nickname=names[i];r.online=true;r.state.floor=uint16_t(5+i*2);r.state.lives=uint8_t(4-i);r.state.progress=i%3;r.state.time=47;fixture.push_back(r);}
  auto local=fixture.front().state;auto rows=ki::hudRows(fixture,1,local,true,83421,0);
  if(int(rows.size())!=count||rows.front().id!=unsigned(count)||rows.back().id!=1)throw std::runtime_error("HUD ordering/count");
  std::vector<uint32_t> full(nativeFrame.data(),nativeFrame.data()+RaceW*RaceH);ki::renderRaceHud(full.data(),*gfx,rows,1,83421,false);
  unsigned colorChanged=0;
  for(int y=0;y<H;y++)for(int x=0;x<W;x++)if((full[y*W+x]&0xffffffu)!=(nativeFrame.data()[y*W+x]&0xffffffu)){
   if(!ki::hudContains(x,y,83421))throw std::runtime_error("fixture composition changed game outside HUD");++colorChanged;}
  if(colorChanged<100)throw std::runtime_error("missing translucent HUD");
  auto bmpPath=path;bmpPath+=("-"+std::to_string(count)+"-jugadores.bmp");
  std::ofstream f(bmpPath,std::ios::binary);auto u16=[&](unsigned v){f.put(v&255);f.put(v>>8&255);};auto u32=[&](uint32_t v){for(int z=0;z<4;z++)f.put((v>>(8*z))&255);};
  f.write("BM",2);u32(54+RaceW*RaceH*4);u32(0);u32(54);u32(40);u32(RaceW);u32(unsigned(-RaceH));u16(1);u16(32);u32(0);u32(RaceW*RaceH*4);u32(0);u32(0);u32(0);u32(0);
  for(auto v:full)u32(v);if(!f)throw std::runtime_error("HUD fixture capture");
  report<<"PASS "<<count<<" players: expected sorted IDs, 12-char nickname, outside overlay exact; fixture timer 1:23.4.\n";
 }

 return 0;
}
// Real local replay fixture: no ROM data or replay is exported.
int headlessReward(const std::filesystem::path& path,const std::filesystem::path& replay){
 if(std::filesystem::exists(path))throw std::runtime_error("reward report exists");
 std::ifstream in(replay);std::string magic;int floor=0;
 if(!(in>>magic>>floor)||magic!="KI_REPLAY_V1"||floor<1||floor>100)throw std::runtime_error("invalid local replay");
 game->reset(floor);presentation.enter(ki::ScreenPhase::Active);
 rewardNotice.clear();int len=0,mask=0,frames=0;bool collected=false;
 while(in>>len>>mask){
  if(len<1||len>200000||mask<0||mask>15||(mask&3)==3||frames>200000-len)throw std::runtime_error("invalid replay row");
  for(int i=0;i<len;i++){
   game->step({bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8)});++frames;
   rewardNotice.advance(game->events(),game->state().stage);if(internalQa)deathDiagnostic.observe(*game);
   const auto&p=game->player();renderedPose=gfx->selectPlayerPose(p.vx,p.vy,p.state,false,walkAccumulator);
   if(rewardNotice.text()){
    auto event=std::find_if(game->events().begin(),game->events().end(),[](auto&e){return e.type==ki::ProgressEventType::TreasureOpened;});
    if(event==game->events().end())throw std::runtime_error("premature label");
    auto t=std::find_if(game->state().treasures.begin(),game->state().treasures.end(),[&](auto&x){return x.slot==event->value&&int(x.reward)==event->detail;});
    if(t==game->state().treasures.end()||!t->opened||t->gone||rewardNotice.code()!=event->detail)throw std::runtime_error("reward state mismatch");
    collected=true;const auto fp=game->fingerprint();rewardText=true;
    if(!composeClient(W,H))throw std::runtime_error("reward render failed");
    GdiFlush();std::vector<uint32_t> with(nativeFrame.data(),nativeFrame.data()+W*H);
    rewardText=false;if(!composeClient(W,H))throw std::runtime_error("reward no-text render failed");
    GdiFlush();unsigned changes=0;for(int y=0;y<H;y++)for(int x=0;x<W;x++)if((with[y*W+x]&0xffffff)!=(nativeFrame.data()[y*W+x]&0xffffff)){if(y<51||y>66)throw std::runtime_error("reward text outside reserved strip");++changes;}
    if(!changes||game->fingerprint()!=fp)throw std::runtime_error("text toggle failed/invariant");
    std::ofstream report(path);report<<"PASS real local replay triggered reward event; "<<changes<<" text pixels below timer; hidden toggle leaves state untouched. Floor "<<floor<<" tick "<<frames<<" reward "<<event->detail<<"\n";
    return 0;
   }
  }
  if(game->state().stage!=ki::ProgressStage::Playing)break;
 }
 if(!collected)throw std::runtime_error("local replay did not collect reward");
 return 1;
}
LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
 switch(msg){
 case WM_KEYDOWN:
  if(!(lp&(1LL<<30))){
   try{
    if(wp=='V'&&(GetKeyState(VK_CONTROL)&0x8000)&&shellPage==ShellPage::Multiplayer&&multiplayerMenu.textEditing()){
      if(OpenClipboard(w)){HANDLE h=GetClipboardData(CF_UNICODETEXT);if(h){const wchar_t* v=static_cast<const wchar_t*>(GlobalLock(h));if(v){std::string txt;size_t cap=GlobalSize(h)/sizeof(wchar_t),i=0;for(;i<cap&&i<=253&&v[i];++i){if(v[i]>127)break;txt.push_back(char(v[i]));}if(i<cap&&i<=253&&v[i]==0&&txt.size()==i&&!txt.empty())multiplayerMenu.paste(txt);GlobalUnlock(h);}}CloseClipboard();}
    }else handleKey(wp);
   }catch(const std::exception&e){MessageBoxW(w,ki::englishUi()?L"Failed to read the floor":ki::japaneseUi()?L"フロアがよめません":L"No se pudo leer el piso",windowTitle().c_str(),MB_ICONERROR);}
  }return 0;
 case WM_CHAR:if(wp>=32&&wp<127)menuText(std::string(1,char(wp)));return 0;
 case WM_DEVICECHANGE:
  if(wp==DBT_DEVICEARRIVAL||wp==DBT_DEVICEREMOVECOMPLETE||wp==DBT_DEVNODES_CHANGED){directPad.requestScan();padMapper.reset();genericRaw={};}return 0;
 case WM_ERASEBKGND:return 1; // all pixels supplied by the buffered WM_PAINT
 case WM_SIZE:InvalidateRect(w,nullptr,FALSE);return 0;
 case WM_PAINT:{
  PAINTSTRUCT ps;HDC dc=BeginPaint(w,&ps);RECT r;GetClientRect(w,&r);
  const int width=static_cast<int>(r.right),height=static_cast<int>(r.bottom);
  if(width>0&&height>0&&composeClient(width,height)){
   // Single visible-DC operation: includes the letterbox and complete frame.
   BitBlt(dc,0,0,width,height,clientFrame.dc(),0,0,SRCCOPY);
  }
  EndPaint(w,&ps);return 0;}
 case WM_DESTROY:running=false;PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(w,msg,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,PWSTR,int show) {
 bool romPickerMode=false,quoxMode=false,profileMode=false,towerMode=false,wingAudioMode=false,globalUiMode=false,smokeMode=false,stressMode=false,pacingMode=false,raceRenderMode=false,rewardRenderMode=false,menuRenderMode=false,localizationMode=false,wideMode=false,wideReplay=false;std::filesystem::path smokeReport,rewardReplay;
 try {
  int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
  wchar_t filename[32768]{};GetModuleFileNameW(nullptr,filename,32768);quoxPath=std::filesystem::path(filename).parent_path()/L"video"/L"quox.mp4";ishtarPath=std::filesystem::path(filename).parent_path()/L"video"/L"ishtar.mp4";
  
  #ifndef KI_RELEASE_BINARY
  stressMode=argc>=2&&std::wstring(argv[1])==L"--headless-render-stress";
  pacingMode=argc>=2&&std::wstring(argv[1])==L"--headless-pacing";
  raceRenderMode=argc>=2&&std::wstring(argv[1])==L"--headless-race-render";
  rewardRenderMode=argc>=2&&std::wstring(argv[1])==L"--headless-reward-render";
  romPickerMode=argc>=2&&std::wstring(argv[1])==L"--headless-rom-picker";quoxMode=argc>=2&&std::wstring(argv[1])==L"--headless-quox";profileMode=argc>=2&&std::wstring(argv[1])==L"--headless-profiles";towerMode=argc>=2&&std::wstring(argv[1])==L"--headless-tower";wingAudioMode=argc>=2&&std::wstring(argv[1])==L"--headless-wing-audio";globalUiMode=argc>=2&&std::wstring(argv[1])==L"--headless-global-ui";menuRenderMode=argc>=2&&std::wstring(argv[1])==L"--headless-menu";localizationMode=argc>=2&&std::wstring(argv[1])==L"--headless-localization";
  wideMode=argc>=2&&std::wstring(argv[1])==L"--headless-wide";wideReplay=argc>=2&&std::wstring(argv[1])==L"--headless-wide-replays";
  smokeMode=romPickerMode||quoxMode||profileMode||towerMode||wingAudioMode||globalUiMode||localizationMode||wideMode||wideReplay||menuRenderMode||rewardRenderMode||raceRenderMode||pacingMode||stressMode||(argc>=2&&std::wstring(argv[1])==L"--headless-smoke");
  #endif
  internalQa=smokeMode;if(!smokeMode){auto dir=std::filesystem::path(filename).parent_path();profilesRoot=dir/L"profiles";loadLanguage(dir/L"language-preference.txt");loadDisplayPrefs(dir/L"display-preference.txt");loadCutscenePrefs(dir/L"cutscene-preference.txt");}legacyLayoutQa=wideMode||wideReplay||raceRenderMode||pacingMode||stressMode||rewardRenderMode;if(smokeMode&&argc!=((quoxMode||profileMode||towerMode||wingAudioMode||rewardRenderMode||wideReplay)?5:4)){if(argv)LocalFree(argv);return 2;}
  std::filesystem::path path,romPreference;bool rememberRom=false;RomDigest acceptedRom{};
  std::string raceIp,raceCode;uint16_t racePort=0;
  raceMode=argc>=2&&(std::wstring(argv[1])==L"--race-host"||std::wstring(argv[1])==L"--race-join");
  if(raceMode){
   if(argc!=4&&argc!=5)throw std::runtime_error("Carrera: --race-host IP PUERTO o --race-join IP PUERTO [ROM]");
   raceHost=std::wstring(argv[1])==L"--race-host";
   std::wstring port=argv[3];auto endpoint=ki::parseRaceEndpoint(argv[2],port,raceHost);
   // Read the ephemeral room code from an inherited process-only environment,
   // not from command-line arguments, disk files, or logs.
   wchar_t secret[21]{};DWORD length=GetEnvironmentVariableW(L"KI_RACE_ROOM_CODE",secret,21);
   SetEnvironmentVariableW(L"KI_RACE_ROOM_CODE",nullptr);
   if(length>=21){SecureZeroMemory(secret,sizeof(secret));throw std::runtime_error("Codigo de sala demasiado largo (8-20 letras/numeros).");}
   bool codeValid=true;for(DWORD i=0;i<length;++i){const wchar_t c=secret[i];if(!((c>=L'0'&&c<=L'9')||(c>=L'A'&&c<=L'Z')||(c>=L'a'&&c<=L'z'))){codeValid=false;break;}raceCode.push_back(char(c));}
   SecureZeroMemory(secret,sizeof(secret));if(!codeValid)throw std::runtime_error("Codigo de sala debe contener solo letras/numeros.");
   raceIp=endpoint.ip;racePort=endpoint.port;raceEndpoint=(raceHost?(endpoint.ipv6?L"IPv6 puerto ":L"IPv4 puerto "):L"Puerto TCP ")+port;

  }
  if(!smokeMode&&!raceMode&&argc>=2&&unsupportedStartupOption(argv[1])){MessageBoxW(nullptr,ki_rom::label(L"Unsupported command option. This edition uses original NES audio only. To start, select your ROM or supply its path.",L"Opción no compatible. Esta edición usa sólo el audio NES original. Selecciona tu ROM o indica su ruta.",L"未対応のオプションです。この版はFCの元の音のみ対応します。ROMのパスを指定してください。"),L"The Quest of Ki",MB_OK|MB_ICONINFORMATION);LocalFree(argv);return 2;}
  if(smokeMode)path=argv[2];else{
   std::filesystem::path explicitPath;if(raceMode&&argc==5)explicitPath=argv[4];else if(!raceMode&&argc>=2)explicitPath=argv[1];
   romPreference=std::filesystem::path(filename).parent_path()/L"rom-location.txt";
   auto validate=[&](const std::filesystem::path& candidate)->std::optional<ki_rom::Error>{RomKind kind;auto error=checkStartupRom(candidate,&kind,&acceptedRom);if(error)return error;if(kind==RomKind::EquivalentHeader&&!ki_rom::confirmEquivalent())return ki_rom::Error::Declined;return {};};
   auto resolved=ki_rom::resolve(romPreference,explicitPath,validate,ki_rom::nativePick,ki_rom::notify,&rememberRom);
   if(!resolved){if(argv)LocalFree(argv);return 0;}path=*resolved;
  }
  if(smokeMode)smokeReport=argv[3];if(quoxMode||profileMode||towerMode||wingAudioMode||rewardRenderMode||wideReplay)rewardReplay=argv[4];
  if(argv)LocalFree(argv);
  if(romPickerMode)return headlessRomPicker(smokeReport,path);
  localSkin.load(std::filesystem::path(filename).parent_path()/L"skin.kis");
  std::ifstream input(path,std::ios::binary);std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)),std::istreambuf_iterator<char>{});auto romKind=classifyRom(bytes);auto actualId=romDigest(bytes.data(),bytes.size());if(!actualId||(romKind!=RomKind::Exact&&romKind!=RomKind::EquivalentHeader)||(!smokeMode&&*actualId!=acceptedRom))throw std::runtime_error("ROM changed or incompatible during startup");
  if(!smokeMode&&romKind==RomKind::EquivalentHeader)profilesRoot=profilesRoot.parent_path()/L"profiles-equivalent"/digestHex(*actualId);
  bytes=canonicalHeader(std::move(bytes));auto rd=ki::RomData::fromBytes(bytes);rom=&rd;gfx=std::make_unique<ki::RetroGraphics>(rd);raceRomValid=sameRaceRom(bytes);if(!raceRomValid)throw std::runtime_error("ROM payload validation failed");
  audioReady=!smokeMode&&audio.load_rom(bytes)&&wave.open();

  if(!smokeMode&&!raceMode&&animatedCutscenes&&quoxClip.open(quoxPath))quoxClip.at(0); if(!smokeMode&&!raceMode&&animatedCutscenes&&ishtarClip.open(ishtarPath))ishtarClip.at(0); // prime video before game window, never select audio
  if(!wingAudioMode)bytes.clear(); // test uses source ROM only until selector initialization
  game=std::make_unique<ki::Game>(rd,1);if(smokeMode)return quoxMode?headlessQuox(smokeReport,rewardReplay):profileMode?headlessProfiles(smokeReport,rewardReplay):towerMode?headlessTower(smokeReport,rewardReplay):wingAudioMode?headlessWingAudio(smokeReport,rewardReplay,bytes):globalUiMode?headlessGlobalUi(smokeReport):localizationMode?headlessLocalization(smokeReport):wideReplay?headlessWideReplay(smokeReport,rewardReplay):wideMode?headlessWide(smokeReport):menuRenderMode?headlessMenu(smokeReport):rewardRenderMode?headlessReward(smokeReport,rewardReplay):raceRenderMode?headlessRaceRender(smokeReport):(pacingMode?headlessPacing(smokeReport):(stressMode?headlessRenderStress(smokeReport):headlessSmoke(smokeReport)));xbox.initialize();presentation.enter(raceMode?ki::ScreenPhase::Active:ki::ScreenPhase::BootLogo);if(audioReady)audio.stop();
  if(raceMode){const bool ok=raceHost?raceNet.host(raceIp,racePort,raceCode):raceNet.join(raceIp,racePort,raceCode);std::fill(raceCode.begin(),raceCode.end(),'\0');raceCode.clear();if(!ok)throw std::runtime_error(raceNet.error());publishSkin();}
  WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=proc;wc.hInstance=h;wc.lpszClassName=L"KiNativeLab";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hIcon=kiAppIcon(h,false);wc.hIconSm=kiAppIcon(h,true);RegisterClassExW(&wc);
  RECT r{0,0,resolutionWidths[resolutionIndex],resolutionHeights[resolutionIndex]};AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);
  wnd=CreateWindowExW(0,wc.lpszClassName,windowTitle().c_str(),WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,nullptr,nullptr,h,nullptr);
  if(!wnd)throw std::runtime_error("No se pudo crear ventana Win32");setKiWindowIcons(wnd,h);
  directPad.initialize(wnd);loadBindings(std::filesystem::path(filename));
  DEV_BROADCAST_DEVICEINTERFACE_W filter{};filter.dbcc_size=sizeof(filter);filter.dbcc_devicetype=DBT_DEVTYP_DEVICEINTERFACE;
  // GUID_DEVINTERFACE_HID; only HID interface notifications, no system changes.
  filter.dbcc_classguid={0x4d1e55b2,0xf16f,0x11cf,{0x88,0xcb,0x00,0x11,0x11,0x00,0x00,0x30}};
  HDEVNOTIFY hidNotify=RegisterDeviceNotificationW(wnd,&filter,DEVICE_NOTIFY_WINDOW_HANDLE);
  if(!composeClient(480,270)){DestroyWindow(wnd);return 1;} // first successful off-screen boot render
  if(rememberRom&&!ki_rom::write(romPreference,path))ki_rom::notify(ki_rom::Error::Save);
  resizeMode();ShowWindow(wnd,show);UpdateWindow(wnd);
  using clock=std::chrono::steady_clock;
  const auto dt=std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(1.0/ki::TickHz));
  auto next=clock::now()+dt;ki::FrameWait frameWait;
  while(running){
   MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){if(msg.message==WM_QUIT){running=false;break;}TranslateMessage(&msg);DispatchMessageW(&msg);}
   if(!running)break;
   const auto now=clock::now();
   if(now<next){frameWait.until(next);continue;}
   int steps=0;while(now>=next&&steps<6){simulate();next+=dt;++steps;}
   if(steps==6&&now>=next)next=now+dt; // bound catch-up as in old 100 ms clamp
   if(steps){InvalidateRect(wnd,nullptr,FALSE);UpdateWindow(wnd);} // immediate single buffered paint
  }
  if(hidNotify)UnregisterDeviceNotification(hidNotify);
  raceNet.close();wave.close();game.reset();gfx.reset();return 0;
 }catch(const std::exception&e){if(smokeMode){if(!smokeReport.empty()){std::ofstream f(smokeReport,std::ios::app);f<<"FAIL "<<e.what()<<"\n";}return 1;}MessageBoxW(nullptr,ki::englishUi()?L"Could not start the game. Check the original ROM and configuration.":ki::japaneseUi()?L"ゲームをはじめられません。ROM とせっていをかくにんしてください。":L"No se pudo iniciar el juego. Revisa la ROM original y la configuración.",windowTitle().c_str(),MB_ICONERROR);return 1;}
}

