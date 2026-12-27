#pragma once
#define DIRECTINPUT_VERSION 0x0800
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dinput.h>
#include <string>
#include <vector>
#include <set>
#include <cwctype>
#include <algorithm>
#include <iterator>
#include "generic_input.hpp"
namespace ki {
inline std::wstring upperPath(std::wstring s){
 for(auto& c:s)c=static_cast<wchar_t>(std::towupper(c));return s;
}
// Microsoft documents PNP instance ID IG_ as XInput/XUSB indication. Here we
// query RawInput HID paths (no WMI service/config) and additionally device path.
inline std::set<std::uint32_t> xinputProductIds(){
 std::set<std::uint32_t> ids;UINT count=0;
 if(GetRawInputDeviceList(nullptr,&count,sizeof(RAWINPUTDEVICELIST))==UINT(-1)||!count||count>4096)return ids;
 std::vector<RAWINPUTDEVICELIST> devices(count);
 UINT got=GetRawInputDeviceList(devices.data(),&count,sizeof(RAWINPUTDEVICELIST));if(got==UINT(-1)||got>devices.size())return ids;
 for(UINT i=0;i<got;++i){
  const auto& d=devices[i];if(d.dwType!=RIM_TYPEHID)continue;
  UINT chars=0;GetRawInputDeviceInfoW(d.hDevice,RIDI_DEVICENAME,nullptr,&chars);
  if(!chars||chars>32768)continue;
  std::wstring path(chars,L'\0');if(GetRawInputDeviceInfoW(d.hDevice,RIDI_DEVICENAME,path.data(),&chars)==UINT(-1))continue;
  if(upperPath(path).find(L"IG_")==std::wstring::npos)continue;
  RID_DEVICE_INFO info{};info.cbSize=sizeof(info);UINT size=sizeof(info);
  if(GetRawInputDeviceInfoW(d.hDevice,RIDI_DEVICEINFO,&info,&size)!=UINT(-1)&&info.dwType==RIM_TYPEHID){
   auto vid=info.hid.dwVendorId&0xffffu,pid=info.hid.dwProductId&0xffffu;ids.insert(vid|(pid<<16));
  }
 }
 return ids;
}
class DirectInputPad {
 HMODULE module_=nullptr;
 IDirectInput8W* di_=nullptr;
 IDirectInputDevice8W* device_=nullptr;
 HWND window_=nullptr;
 bool focused_=false,acquired_=false,initialized_=false,scanPending_=true;
 unsigned cooldown_=0,failures_=0,slot_=4;
 std::uint32_t product_=0;
 std::wstring name_;
 struct Range{bool present=false;LONG low=-32768,high=32767;};
 std::array<Range,8> ranges_{};
 unsigned enumerated_=0,duplicates_=0;
 using CreateFn=HRESULT(WINAPI*)(HINSTANCE,DWORD,REFIID,LPVOID*,LPUNKNOWN);
 static BOOL CALLBACK collect(const DIDEVICEINSTANCEW* instance,VOID* context){
  auto& v=*static_cast<std::vector<DIDEVICEINSTANCEW>*>(context);
  if(v.size()>=64)return DIENUM_STOP;
  try{v.push_back(*instance);}catch(...){return DIENUM_STOP;}
  return DIENUM_CONTINUE;
 }
 static int indexOf(DWORD offset){
  constexpr DWORD offsets[]={DIJOFS_X,DIJOFS_Y,DIJOFS_Z,DIJOFS_RX,DIJOFS_RY,DIJOFS_RZ,DIJOFS_SLIDER(0),DIJOFS_SLIDER(1)};
  for(int i=0;i<8;++i)if(offsets[i]==offset)return i;return -1;
 }
 static BOOL CALLBACK axis(const DIDEVICEOBJECTINSTANCEW* obj,VOID* context){
  auto& self=*static_cast<DirectInputPad*>(context);int i=indexOf(obj->dwOfs);if(i<0)return DIENUM_CONTINUE;
  DIPROPRANGE range{};range.diph.dwSize=sizeof(range);range.diph.dwHeaderSize=sizeof(DIPROPHEADER);
  range.diph.dwObj=obj->dwType;range.diph.dwHow=DIPH_BYID;range.lMin=-32768;range.lMax=32767;
  const bool set=SUCCEEDED(self.device_->SetProperty(DIPROP_RANGE,&range.diph));
  if(FAILED(self.device_->GetProperty(DIPROP_RANGE,&range.diph))&&!set)return DIENUM_CONTINUE;
  if(range.lMin>=range.lMax)return DIENUM_CONTINUE;
  self.ranges_[i]={true,range.lMin,range.lMax};
  DIPROPDWORD dz{};dz.diph.dwSize=sizeof(dz);dz.diph.dwHeaderSize=sizeof(DIPROPHEADER);dz.diph.dwObj=obj->dwType;dz.diph.dwHow=DIPH_BYID;dz.dwData=0;
  self.device_->SetProperty(DIPROP_DEADZONE,&dz.diph);
  return DIENUM_CONTINUE;
 }
 static int normalize(LONG value,const Range& r){
  if(!r.present)return 0;
  auto v=std::clamp<long long>(value,r.low,r.high);
  const auto span=static_cast<long long>(r.high)-r.low;
  return int((v-r.low)*65535/span-32768);
 }
 void releaseDevice(){
  if(device_){device_->Unacquire();device_->Release();device_=nullptr;}
  acquired_=false;failures_=0;product_=0;name_.clear();ranges_={};
 }
 bool isDuplicate(IDirectInputDevice8W* d,std::uint32_t product,const std::set<std::uint32_t>& ids){
  if(ids.count(product))return true;
  DIPROPGUIDANDPATH gp{};gp.diph.dwSize=sizeof(gp);gp.diph.dwHeaderSize=sizeof(DIPROPHEADER);
  gp.diph.dwHow=DIPH_DEVICE;
  if(SUCCEEDED(d->GetProperty(DIPROP_GUIDANDPATH,&gp.diph))){
   if(upperPath(gp.wszPath).find(L"IG_")!=std::wstring::npos)return true;
  }
  return false;
 }
 bool scan(){
  if(!di_||!window_)return false;
  std::vector<DIDEVICEINSTANCEW> list;
  if(FAILED(di_->EnumDevices(DI8DEVCLASS_GAMECTRL,collect,&list,DIEDFL_ATTACHEDONLY)))return false;
  enumerated_=static_cast<unsigned>(list.size());duplicates_=0;
  const auto ids=xinputProductIds();
  for(const auto& i:list){
   IDirectInputDevice8W* d=nullptr;
   const auto product=static_cast<std::uint32_t>(i.guidProduct.Data1);
   if(FAILED(di_->CreateDevice(i.guidInstance,&d,nullptr))||!d)continue;
   if(isDuplicate(d,product,ids)){++duplicates_;d->Release();continue;}
   if(FAILED(d->SetDataFormat(&c_dfDIJoystick2))||FAILED(d->SetCooperativeLevel(window_,DISCL_FOREGROUND|DISCL_NONEXCLUSIVE))){d->Release();continue;}
   device_=d;product_=product;name_=i.tszProductName;ranges_={};
   device_->EnumObjects(axis,this,DIDFT_AXIS);
   ++slot_;if(slot_<4)slot_=4;
   acquired_=false;failures_=0;
   return true;
  }
  return false;
 }
 public:
 DirectInputPad()=default;DirectInputPad(const DirectInputPad&)=delete;DirectInputPad& operator=(const DirectInputPad&)=delete;
 ~DirectInputPad(){releaseDevice();if(di_)di_->Release();if(module_)FreeLibrary(module_);}
 bool initialize(HWND w){
  if(initialized_)return di_!=nullptr;initialized_=true;window_=w;
  wchar_t sys[32768]{};UINT n=GetSystemDirectoryW(sys,static_cast<UINT>(std::size(sys)));if(!n||n>=std::size(sys))return false;
  auto full=std::wstring(sys,n)+L"\\dinput8.dll";
  module_=LoadLibraryW(full.c_str());if(!module_)return false;
  auto fn=reinterpret_cast<CreateFn>(GetProcAddress(module_,"DirectInput8Create"));if(!fn)return false;
  return SUCCEEDED(fn(GetModuleHandleW(nullptr),DIRECTINPUT_VERSION,IID_IDirectInput8W,reinterpret_cast<void**>(&di_),nullptr))&&di_;
 }
 bool available()const{return di_!=nullptr;}
 const std::wstring& name()const{return name_;}
 unsigned enumerated()const{return enumerated_;}
 unsigned duplicates()const{return duplicates_;}
 bool hasDevice()const{return device_!=nullptr;}
 void setFocus(bool on){
  if(focused_==on)return;focused_=on;
  if(!on&&device_){device_->Unacquire();acquired_=false;}
  if(on&&!device_){cooldown_=0;scanPending_=true;}
 }
 // Optional explicit rescan (F5); don't make exclusive or background acquisitions.
 void requestScan(){releaseDevice();cooldown_=0;scanPending_=true;}
 RawPad poll(bool allowScan=true){
  if(!di_||!focused_)return {};
  if(!device_){if(!allowScan||!scanPending_)return {};if(cooldown_){--cooldown_;return {};}scanPending_=false;if(!scan())return {};}
  if(!acquired_){
   HRESULT hr=device_->Acquire();
   if(FAILED(hr)){if(hr==DIERR_UNPLUGGED||++failures_>30){releaseDevice();cooldown_=29;scanPending_=true;}return {};}
   acquired_=true;
  }
  device_->Poll();DIJOYSTATE2 s{};
  HRESULT hr=device_->GetDeviceState(sizeof(s),&s);
  if(FAILED(hr)){
   acquired_=false;
   if(hr==DIERR_UNPLUGGED||++failures_>30){releaseDevice();cooldown_=29;scanPending_=true;}
   return {};
  }
  failures_=0;
  RawPad out;out.connected=true;out.slot=slot_;out.product=product_;
  LONG v[]={s.lX,s.lY,s.lZ,s.lRx,s.lRy,s.lRz,s.rglSlider[0],s.rglSlider[1]};
  for(int i=0;i<8;++i){out.axisPresent[i]=ranges_[i].present;out.axes[i]=normalize(v[i],ranges_[i]);}
  for(int i=0;i<4;++i)out.hats[i]=s.rgdwPOV[i];
  for(int i=0;i<128;++i)out.buttons[i]=(s.rgbButtons[i]&0x80)!=0;
  return out;
 }
 // Diagnostic enumeration only without taking foreground; no acquire.
 bool probe(){return scan();}
};
}

