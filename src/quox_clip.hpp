#pragma once
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#include <vector>
#include <filesystem>
#include <cstring>
// Windows-provided video-only H.264 decoder. No audio stream selected.
class QuoxClip {
 HMODULE mfplat=nullptr,mfread=nullptr;
 decltype(&MFStartup) startMF=nullptr;decltype(&MFShutdown) stopMF=nullptr;
 decltype(&MFCreateAttributes) attributesMF=nullptr;decltype(&MFCreateMediaType) mediaTypeMF=nullptr;
 decltype(&MFGetStrideForBitmapInfoHeader) strideMF=nullptr;decltype(&MFCreateSourceReaderFromURL) readerMF=nullptr;
 bool loadMF(){mfplat=LoadLibraryExW(L"mfplat.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);mfread=LoadLibraryExW(L"mfreadwrite.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!mfplat||!mfread)return false;
  startMF=reinterpret_cast<decltype(startMF)>(GetProcAddress(mfplat,"MFStartup"));stopMF=reinterpret_cast<decltype(stopMF)>(GetProcAddress(mfplat,"MFShutdown"));attributesMF=reinterpret_cast<decltype(attributesMF)>(GetProcAddress(mfplat,"MFCreateAttributes"));mediaTypeMF=reinterpret_cast<decltype(mediaTypeMF)>(GetProcAddress(mfplat,"MFCreateMediaType"));strideMF=reinterpret_cast<decltype(strideMF)>(GetProcAddress(mfplat,"MFGetStrideForBitmapInfoHeader"));readerMF=reinterpret_cast<decltype(readerMF)>(GetProcAddress(mfread,"MFCreateSourceReaderFromURL"));return startMF&&stopMF&&attributesMF&&mediaTypeMF&&strideMF&&readerMF;}
 IMFSourceReader* reader=nullptr; bool mf=false,com=false,attempted=false; int current=-1; LONG stride=0;
 template<class T> static void release(T*&p){if(p){p->Release();p=nullptr;}}
 bool read(){
  for(int tries=0;tries<40;++tries){DWORD flags=0;IMFSample* s=nullptr;LONGLONG stamp=0;HRESULT hr=reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM,0,nullptr,&flags,&stamp,&s);
   if(FAILED(hr)||flags&MF_SOURCE_READERF_ENDOFSTREAM){release(s);return false;}if(!s)continue;
   IMFMediaBuffer* b=nullptr;bool ok=false;if(SUCCEEDED(s->ConvertToContiguousBuffer(&b))){
    IMF2DBuffer* d=nullptr;BYTE* p=nullptr;LONG pitch=0;DWORD max=0,n=0;
    if(SUCCEEDED(b->QueryInterface(IID_IMF2DBuffer,(void**)&d))&&SUCCEEDED(d->Lock2D(&p,&pitch))){
      if(std::abs(pitch)>=width*4){for(int y=0;y<height;y++)std::memcpy(frame.data()+size_t(y)*width,p+ptrdiff_t(y)*pitch,width*4);ok=true;}d->Unlock2D();
    }else if(SUCCEEDED(b->Lock(&p,&max,&n))){
      LONG pitch=stride?stride:width*4;if(std::abs(pitch)>=width*4&&n>=size_t(std::abs(pitch))*height){BYTE* top=pitch<0?p+size_t(-pitch)*(height-1):p;for(int y=0;y<height;y++)std::memcpy(frame.data()+size_t(y)*width,top+ptrdiff_t(y)*pitch,width*4);ok=true;}b->Unlock();
    }release(d);release(b);
   }release(s);if(ok){++current;return true;}return false;
  }return false;
 }
 bool rewind(){PROPVARIANT v{};v.vt=VT_I8;v.hVal.QuadPart=0;current=-1;return SUCCEEDED(reader->SetCurrentPosition(GUID{},v));}
 public:
 static constexpr int width=1280,height=720; const int frames; explicit QuoxClip(int count=216):frames(count){}std::vector<uint32_t> frame;
 ~QuoxClip(){release(reader);if(mf&&stopMF)stopMF();if(com)CoUninitialize();if(mfread)FreeLibrary(mfread);if(mfplat)FreeLibrary(mfplat);}
 bool open(const std::filesystem::path&p,bool allowMedia=true){if(attempted)return reader!=nullptr;attempted=true;if(!allowMedia||!std::filesystem::is_regular_file(p)||!loadMF())return false;
  HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);if(SUCCEEDED(hr))com=true;else if(hr!=RPC_E_CHANGED_MODE)return false;
  if(FAILED(startMF(MF_VERSION,MFSTARTUP_FULL)))return false;mf=true;IMFAttributes* a=nullptr;IMFMediaType* t=nullptr;auto fail=[&](){release(t);release(a);release(reader);return false;};
  if(FAILED(attributesMF(&a,2)))return fail();if(FAILED(a->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE)))return fail();
  if(FAILED(readerMF(p.c_str(),a,&reader)))return fail();
  if(FAILED(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE))||FAILED(reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM,TRUE)))return fail();
  if(FAILED(mediaTypeMF(&t))||FAILED(t->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video))||FAILED(t->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32))||FAILED(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,nullptr,t)))return fail();
  release(t);if(FAILED(reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,&t)))return fail();UINT32 w=0,h=0,n=0,d=0,rawStride=0;
  if(FAILED(MFGetAttributeSize(t,MF_MT_FRAME_SIZE,&w,&h))||w!=width||h!=height||FAILED(MFGetAttributeRatio(t,MF_MT_FRAME_RATE,&n,&d))||n!=24*d)return fail();
  if(SUCCEEDED(t->GetUINT32(MF_MT_DEFAULT_STRIDE,&rawStride)))stride=LONG(rawStride);else strideMF(MFVideoFormat_RGB32.Data1,width,&stride);
  release(t);release(a);frame.resize(size_t(width)*height);return true;
 }
 bool at(int frameIndex){if(!reader)return false;frameIndex=std::clamp(frameIndex,0,frames-1);if(frameIndex<current&&!rewind())return false;while(current<frameIndex)if(!read()){release(reader);return false;}return true;}
};
