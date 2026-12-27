#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>
#include <string>
#include <iterator>
#include "input.hpp"
namespace ki {
// Windows system DLL only; no downloaded drivers or external dependencies.
// Poll one connected XInput slot. When absent, probe every 30 updates.
class XInputPad {
 HMODULE module_=nullptr;
 using GetStateFn=DWORD (WINAPI*)(DWORD,XINPUT_STATE*);
 GetStateFn getState_=nullptr;
 unsigned active_=4,retry_=0;
 std::wstring dll_;
 public:
 ~XInputPad(){if(module_)FreeLibrary(module_);}
 XInputPad()=default;XInputPad(const XInputPad&)=delete;XInputPad& operator=(const XInputPad&)=delete;
 bool initialize(){
  if(getState_)return true;
  wchar_t sys[32768]{};const UINT n=GetSystemDirectoryW(sys,static_cast<UINT>(std::size(sys)));
  if(n==0||n>=std::size(sys))return false;
  const wchar_t* candidates[]={L"xinput1_4.dll",L"xinput9_1_0.dll",L"xinput1_3.dll"};
  for(auto name:candidates){
   // Fully qualified trusted system path; never search working dir/PATH.
   std::wstring full=std::wstring(sys,n)+L"\\"+name;
   HMODULE h=LoadLibraryW(full.c_str());if(!h)continue;
   auto fn=reinterpret_cast<GetStateFn>(GetProcAddress(h,"XInputGetState"));
   if(fn){module_=h;getState_=fn;dll_=name;return true;}FreeLibrary(h);
  }
  return false;
 }
 bool available()const{return getState_!=nullptr;}
 const std::wstring& dllName()const{return dll_;}
 PadSample poll(){
  if(!getState_)return {};
  XINPUT_STATE s{};
  if(active_<4){
   if(getState_(active_,&s)==ERROR_SUCCESS)return {true,active_,s.Gamepad.wButtons,s.Gamepad.sThumbLX,s.Gamepad.sThumbLY};
   active_=4;retry_=0;
  }
  if(retry_){--retry_;return {};}
  for(unsigned i=0;i<4;++i){
   s={};if(getState_(i,&s)==ERROR_SUCCESS){active_=i;return {true,i,s.Gamepad.wButtons,s.Gamepad.sThumbLX,s.Gamepad.sThumbLY};}
  }
  retry_=29;return {};
 }
 unsigned connectedCount()const{
  if(!getState_)return 0;
  unsigned n=0;for(unsigned i=0;i<4;++i){XINPUT_STATE s{};if(getState_(i,&s)==ERROR_SUCCESS)++n;}return n;
 }
};
} // namespace ki

