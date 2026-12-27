#pragma once
#include <string>
#include <cstdint>
#include <stdexcept>
namespace ki {
struct EndpointText {std::string ip;uint16_t port;bool ipv6;};
inline EndpointText parseRaceEndpoint(std::wstring ip,const std::wstring& port,bool host){
 if(ip.size()>=2&&ip.front()==L'['&&ip.back()==L']')ip=ip.substr(1,ip.size()-2);
 bool ipv6=ip.find(L':')!=std::wstring::npos;
 const wchar_t* chars=host||ipv6?L"0123456789abcdefABCDEF:.%":L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-";
 if(ip.empty()||ip.size()>(host||ipv6?64u:253u)||ip.find_first_not_of(chars)!=std::wstring::npos||port.empty()||port.size()>5||port.find_first_not_of(L"0123456789")!=std::wstring::npos)
  throw std::runtime_error(host?"Anfitrion: IP literal y puerto separado.":"Invitado: IP o dominio del tunel, y puerto TCP separado (sin URL).");
 long value=std::stol(port);if(value<(host?1024:1)||value>65535)throw std::runtime_error(host?"Puerto del anfitrion debe estar entre 1024 y 65535.":"Puerto TCP externo debe estar entre 1 y 65535.");
 return {std::string(ip.begin(),ip.end()),uint16_t(value),ipv6};
}
}
