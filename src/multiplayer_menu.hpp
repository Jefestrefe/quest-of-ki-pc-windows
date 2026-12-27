#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace ki {
class MultiplayerMenu {
public:
 struct Request {bool host; std::string address; uint16_t port; std::string code,nickname;};
 struct Row {std::string label,value; bool selected=false,editing=false;};
 struct View {std::string title,message; std::vector<Row> rows;};
private:
 enum class Page{Closed, Choice, Form, Confirm, Pending};
 Page page_=Page::Closed; bool host_=false,editing_=false; size_t row_=0,cursor_=0; std::string addr_,port_,code_,nick_,message_;
 std::optional<Request> req_;
 static bool alpha(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
 static bool digit(char c){return c>='0'&&c<='9';}
 static bool alnum(char c){return alpha(c)||digit(c);}
 static int hex(char c){return digit(c)?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
 static bool number(std::string_view s,uint32_t &n,uint32_t max){if(s.empty())return false;n=0;for(char c:s){if(!digit(c)||n>(max-uint32_t(c-'0'))/10)return false;n=n*10+c-'0';}return true;}
 static bool ipv4(std::string_view s,std::vector<uint32_t>& out){for(int i=0;i<4;i++){size_t p=s.find('.');if((p==s.npos)!=(i==3))return false;auto t=s.substr(0,p);uint32_t x;if(t.size()>3||(t.size()>1&&t[0]=='0')||!number(t,x,255))return false;out.push_back(x);if(p!=s.npos)s.remove_prefix(p+1);}return true;}
 static bool groups(std::string_view s,std::vector<uint32_t>& g,bool tail){if(s.empty())return true;while(true){auto p=s.find(':');auto t=s.substr(0,p);if(t.empty())return false;
 if(t.find('.')!=t.npos){std::vector<uint32_t> a;if(!tail||p!=s.npos||!ipv4(t,a))return false;g.push_back(a[0]*256+a[1]);g.push_back(a[2]*256+a[3]);}else{if(t.size()>4)return false;uint32_t x=0;for(char c:t){int h=hex(c);if(h<0)return false;x=x*16+h;}g.push_back(x);}
 if(p==s.npos)break;
 s.remove_prefix(p+1);if(s.empty())return false;}return true;}
 static bool hostname(std::string_view s){if(s.empty()||s.size()>253)return false;bool letter=false;size_t n=0;char prev=0;for(char c:s){if(c=='.'){if(n==0||prev=='-')return false;n=0;}else{letter|=alpha(c);if(!(alnum(c)||c=='-')||(!n&&c=='-')||++n>63)return false;}prev=c;}return letter&&prev!='-';}
 // Same literal policy as RaceNet; no DNS lookup. Actual transport revalidates.
 static bool addrAllowed(std::string_view s,bool host,bool &public_){public_=false;if(s.empty()||s.size()>253)return false;auto literal=s;bool bracket=literal[0]=='[';
 if(bracket){if(literal.size()<3||literal.back()!=']')return false;literal.remove_prefix(1);literal.remove_suffix(1);}
 std::vector<uint32_t> a;
 if(literal.size()<=80&&ipv4(literal,a)){bool local=a[0]==127||a[0]==10||(a[0]==172&&a[1]>=16&&a[1]<=31)||(a[0]==192&&a[1]==168)||(a[0]==169&&a[1]==254);public_=!local;return local||(!host&&a[0]>0&&a[0]<224);}
 if(literal.size()<=80&&literal.find(':')!=literal.npos){uint32_t scope=0;auto p=literal.find('%');if(p!=literal.npos){auto suffix=literal.substr(p+1);if(suffix.size()>10||!number(suffix,scope,UINT32_MAX)||!scope)return false;literal=literal.substr(0,p);}
 auto dc=literal.find("::");std::vector<uint32_t> l,r;
 if(dc==literal.npos){if(!groups(literal,l,true)||l.size()!=8)return false;}
 else{if(!groups(literal.substr(0,dc),l,false)||!groups(literal.substr(dc+2),r,true)||l.size()+r.size()>=8)return false;l.resize(8-r.size(),0);l.insert(l.end(),r.begin(),r.end());}
 bool loop=true;for(int i=0;i<7;i++)loop&=l[i]==0;loop&=l[7]==1;bool ula=(l[0]&0xfe00)==0xfc00,global=(l[0]&0xe000)==0x2000,link=(l[0]&0xffc0)==0xfe80;public_=global;return (loop||ula||global||link)&&((scope!=0)==link);}
 public_=true;return !host&&!bracket&&hostname(s);}
 static void wipe(std::string& s){std::fill(s.begin(),s.end(),'\0');s.clear();}
 size_t count() const {return page_==Page::Choice?3:page_==Page::Form?6:page_==Page::Confirm?2:0;}
 std::string* field(){if(page_!=Page::Form)return nullptr;switch(row_){case 0:return &addr_;case 1:return &port_;case 2:return &code_;case 3:return &nick_;default:return nullptr;}}
 void clearReq(){if(req_){wipe(req_->code);req_.reset();}}
 void form(bool h){wipe(code_);clearReq();host_=h;page_=Page::Form;addr_=h?"127.0.0.1":"";port_="24987";nick_.clear();message_.clear();row_=0;editing_=false;}
 void submit(){bool p=false;uint32_t n=0;if(!addrAllowed(addr_,host_,p)){message_=host_?"IP local o IPv6 unicast literal requerida":"IP o dominio valido requerido";row_=0;return;}if(!number(port_,n,65535)||n<(host_?1024u:1u)){message_=host_?"Puerto TCP: 1024 a 65535":"Puerto TCP: 1 a 65535";row_=1;return;}if((code_.empty()&&p)||(!code_.empty()&&(code_.size()<8||code_.size()>20||!std::all_of(code_.begin(),code_.end(),alnum)))){message_="Codigo: 8-20 letras/numeros";row_=2;return;}
 if(host_&&p&&page_!=Page::Confirm){page_=Page::Confirm;row_=1;message_.clear();return;}
 req_=Request{host_,addr_,uint16_t(n),code_,nick_};wipe(code_);page_=Page::Pending;message_.clear();}
 void put(std::string_view s,bool replace){if(!editing_)return;auto* f=field();if(!f)return;size_t cap=row_==0?253:row_==1?5:row_==2?20:12;if(replace&&s.size()>cap){message_="Texto demasiado largo";return;}std::string clean;for(char c:s){if(clean.size()>=cap)break;bool ok=row_==0?(alnum(c)||c=='.'||c==':'||c=='%'||c=='-'||c=='['||c==']'):row_==1?digit(c):row_==2?alnum(c):alnum(c)||c=='_'||c=='-';if(!ok){message_="Caracter no permitido";return;}clean.push_back(c);}if(replace){*f=std::move(clean);cursor_=f->size();}else{if(clean.size()>cap-f->size())clean.resize(cap-f->size());f->insert(cursor_,clean);cursor_+=clean.size();}message_.clear();}
public:
 bool active() const{return page_!=Page::Closed;}
 bool textEditing() const{return editing_;}
 void open(){close();page_=Page::Choice;}
 void close(){wipe(code_);clearReq();page_=Page::Closed;row_=0;editing_=false;message_.clear();addr_.clear();port_.clear();nick_.clear();}
 void up(){if(!editing_&&count())row_=(row_+count()-1)%count();}
 void down(){if(!editing_&&count())row_=(row_+1)%count();}
 void left(){if(editing_){if(cursor_)--cursor_;}else up();}
 void right(){if(editing_){auto*f=field();if(f&&cursor_<f->size())++cursor_;}else down();}
 void accept(){if(page_==Page::Choice){if(row_==2)close();else form(row_==0);}else if(page_==Page::Form){if(editing_){editing_=false;return;}if(auto*f=field()){editing_=true;cursor_=f->size();message_.clear();}else if(row_==4)submit();else back();}else if(page_==Page::Confirm){if(row_==0)submit();else back();}else if(page_==Page::Pending)back();}
 void back(){if(editing_){editing_=false;return;}clearReq();if(page_==Page::Form){wipe(code_);page_=Page::Choice;row_=host_?0:1;message_.clear();}else if(page_==Page::Confirm||page_==Page::Pending){page_=Page::Form;row_=4;message_.clear();}else close();}
 void text(std::string_view s){put(s,false);}
 void paste(std::string_view s){if(row_==0||row_==3)put(s,true);}
 void erase(){if(editing_&&cursor_){auto*f=field();if(f){f->erase(--cursor_,1);}}}
 std::optional<Request> takeRequest(){auto r=req_;clearReq();return r;}
 void fail(std::string_view /* detail */){clearReq();wipe(code_);page_=Page::Form;row_=2;editing_=false;message_="No se pudo conectar. Revisa IP, puerto y codigo.";}
 View view() const {View v;v.message=message_;auto add=[&](std::string l,std::string val=""){size_t i=v.rows.size();v.rows.push_back({std::move(l),std::move(val),row_==i,row_==i&&editing_});};
 switch(page_){case Page::Choice:v.title="MULTIPLAYER";add("Crear sala");add("Unirse a sala");add("Volver");break;
 case Page::Form:v.title=host_?"CREAR SALA":"UNIRSE A SALA";add(host_?"IP local/global":"IP o dominio",addr_);add("Puerto TCP",port_);add("Codigo",std::string(code_.size(),'*'));add("Apodo",nick_.empty()?"(Jugador N)":nick_);add(host_?"Crear":"Unirse");add("Volver");break;
 case Page::Confirm:v.title="CONFIRMAR IPv6 GLOBAL";v.message="Sala accesible desde Internet. Solo con amigos; TCP sin cifrar.";add("Confirmar");add("Volver");break;
 case Page::Pending:v.title="CONECTANDO";v.message="Espera o pulsa Volver";add("Volver");break;default:break;}return v;}
};
}
