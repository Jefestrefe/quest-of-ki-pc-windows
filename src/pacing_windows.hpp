#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <chrono>
#include <algorithm>
namespace ki {
// Relative high-resolution waitable timer, local to this process. No global
// timeBeginPeriod, system settings, or busy spin. Windows <1803 falls back.
class FrameWait {
 HANDLE timer_=nullptr;bool high_=false;
 public:
 FrameWait(){timer_=CreateWaitableTimerExW(nullptr,nullptr,0x2,TIMER_ALL_ACCESS);high_=timer_!=nullptr;if(!timer_)timer_=CreateWaitableTimerW(nullptr,FALSE,nullptr);}
 ~FrameWait(){if(timer_)CloseHandle(timer_);}
 FrameWait(const FrameWait&)=delete;FrameWait& operator=(const FrameWait&)=delete;
 bool highResolution()const{return high_;}
 void until(std::chrono::steady_clock::time_point deadline,bool messages=true){
  auto remaining=deadline-std::chrono::steady_clock::now();if(remaining<=decltype(remaining)::zero())return;
  auto ticks=std::chrono::duration_cast<std::chrono::nanoseconds>(remaining).count()/100;
  LARGE_INTEGER due{};due.QuadPart=-std::max<long long>(1,ticks);
  if(timer_&&SetWaitableTimer(timer_,&due,0,nullptr,nullptr,FALSE)){
   if(messages)MsgWaitForMultipleObjectsEx(1,&timer_,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
   else WaitForSingleObject(timer_,INFINITE);
  }else{
   auto timeout=static_cast<DWORD>(std::clamp<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(remaining).count(),1,100));
   if(messages)MsgWaitForMultipleObjectsEx(0,nullptr,timeout,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
   else Sleep(timeout);
  }
 }
};
}
