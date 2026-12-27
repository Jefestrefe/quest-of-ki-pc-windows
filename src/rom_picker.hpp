#pragma once
#include <commdlg.h>
#include <optional>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <functional>
namespace ki_rom {
using Path=std::filesystem::path;
enum class Error {Missing,Invalid,Unverified,Boot,Declined,Preference,Save,Dialog};
// UTF8 path only, never ROM contents. Reject malformed/oversized values.
inline std::optional<Path> read(const Path& p){std::ifstream in(p,std::ios::binary|std::ios::ate);if(!in)return {};auto n=in.tellg();if(n<=0||n>131072)return {};std::string s(size_t(n),'\0');in.seekg(0);in.read(s.data(),n);if(!in||s.find('\0')!=s.npos||s.find('\n')!=s.npos||s.find('\r')!=s.npos)return {};int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);if(count<=0||count>=32768)return {};std::wstring w(size_t(count),L'\0');if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),w.data(),count))return {};Path x(w);if(!x.is_absolute())return {};return x;}
inline bool write(const Path& p,const Path& path){auto w=path.wstring();if(w.empty()||w.size()>=32768||!path.is_absolute())return false;int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,w.data(),int(w.size()),nullptr,0,nullptr,nullptr);if(n<=0)return false;std::vector<uint8_t> s(static_cast<size_t>(n));if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,w.data(),int(w.size()),reinterpret_cast<char*>(s.data()),n,nullptr,nullptr))return false;return ki_profile::atomicBytes(p,s);}
// All startup policy is injectable for wait-free headless QA. Explicit path
// wins even if invalid; never silently use old profile path on explicit error.
using Validate=std::function<std::optional<Error>(const Path&)>;
using Pick=std::function<std::optional<Path>(const Path&)>;
using Notify=std::function<void(Error)>;
inline std::optional<Path> resolve(const Path& prefs,const Path& explicitPath,const Validate& validate,const Pick& picker,const Notify& notify,bool* pendingRemember=nullptr){
 if(pendingRemember)*pendingRemember=false;Path candidate=explicitPath;bool explicitChoice=!candidate.empty();bool remember=explicitChoice;std::error_code ec;
 if(!explicitChoice&&std::filesystem::exists(prefs,ec)){auto old=read(prefs);if(old)candidate=*old;else notify(Error::Preference);}
 for(;;){if(!candidate.empty()){
   auto abs=std::filesystem::absolute(candidate,ec);auto err=ec?std::optional<Error>(Error::Missing):validate(abs);if(!err){if(pendingRemember)*pendingRemember=remember;else if(remember&&!write(prefs,abs))notify(Error::Save);return abs;}notify(*err);
  }
  Path initial=candidate.parent_path();auto next=picker(initial);if(!next)return {};candidate=*next;remember=true;
 }
}
inline const wchar_t* label(const wchar_t*en,const wchar_t*es,const wchar_t*ja){return ki::englishUi()?en:ki::japaneseUi()?ja:es;}
inline const wchar_t* compatibleRomPrompt(){return label(
 L"Required ROM: The Quest of Ki / Ki no Bouken (Japan)\n\nOriginal Japanese Famicom release, unmodified .nes file.\nSize: 196,624 bytes | CRC32: CCC47A57\n\nThis is the only tested release. Equivalent header metadata may be tested after confirmation. Different PRG/CHR contents, translations or patches are not verified.\nPlease select your own compatible ROM. It will not be copied or changed.",
 L"ROM requerida: The Quest of Ki / Ki no Bouken (Japan)\n\nEdición japonesa original de Famicom, archivo .nes sin modificar.\nTamaño: 196.624 bytes | CRC32: CCC47A57\n\nEsta es la única versión probada. Se puede intentar una cabecera equivalente previa confirmación. Contenido PRG/CHR diferente, traducciones o parches no están verificados.\nSelecciona tu propia ROM compatible. No se copiará ni modificará.",
 L"必要なROM: The Quest of Ki / Ki no Bouken (Japan)\n\n日本版ファミコンのオリジナルROM、未改変の .nes ファイル。\nサイズ: 196,624 バイト | CRC32: CCC47A57\n\n動作確認済みはこの日本版のみです。同一内容のヘッダー違いは確認後に利用できます。他の内容、翻訳版、パッチ版は未確認です。\nお持ちの対応ROMを選んでください。コピーや変更は行いません。");}
inline const wchar_t* incompatibleRomPrompt(){return label(
 L"Incompatible or modified ROM. This port requires The Quest of Ki / Ki no Bouken (Japan), original Japanese Famicom release, unmodified .nes, CRC32 CCC47A57. Different layouts or modified contents are not verified. Please select your own compatible ROM.",
 L"ROM incompatible o modificada. Este port requiere The Quest of Ki / Ki no Bouken (Japan), edición japonesa original de Famicom, .nes sin modificar, CRC32 CCC47A57. Otros formatos o contenido modificado no están verificados. Selecciona tu ROM compatible.",
 L"非対応または改変されたROMです。The Quest of Ki / Ki no Bouken (Japan)、日本版ファミコンの未改変 .nes、CRC32 CCC47A57 が必要です。動作確認済みはこの日本版のみです。同一内容のヘッダー違いは確認後に利用できます。他の内容、翻訳版、パッチ版は未確認です。対応ROMを選んでください。");}
inline void notify(Error e){const wchar_t* text=nullptr;switch(e){
 case Error::Missing:text=label(L"The ROM could not be found or opened. Please locate your own original Japanese Quest of Ki ROM (.nes).",L"No se pudo encontrar o abrir la ROM. Ubica tu ROM japonesa original de Quest of Ki (.nes).",L"ROMが見つからないか、開けません。カイの冒険の日本版ROM (.nes) を選んでください。");break;
 case Error::Invalid:text=incompatibleRomPrompt();break;
  case Error::Unverified:text=label(L"This ROM's PRG/CHR contents differ from the verified Japanese Famicom release. This edition cannot validate this revision yet. Please select your own verified ROM or an equivalent-header dump.",L"El contenido PRG/CHR de esta ROM difiere de la edición japonesa verificada. Esta edición aún no puede validar esa revisión. Selecciona tu ROM original verificada o una copia con cabecera equivalente.",L"PRG/CHRが確認済み日本版と異なります。この版ではまだ検証できません。確認済みROMまたは同一内容のヘッダー違いを選んでください。");break;
 case Error::Boot:text=label(L"The selected ROM did not complete the game startup check. Its location was not saved. Please select a compatible ROM.",L"La ROM seleccionada no superó la comprobación de arranque del juego. No se guardó su ubicación. Selecciona una ROM compatible.",L"選択したROMは起動確認に失敗しました。場所は保存されていません。対応ROMを選んでください。");break;
 case Error::Declined:return;
 case Error::Preference:text=label(L"The saved ROM location is invalid. Please select your own ROM again.",L"La ubicación guardada de la ROM no es válida. Selecciona tu ROM otra vez.",L"保存されたROMの場所が無効です。ROMを選び直してください。");break;
 case Error::Save:text=label(L"The ROM is valid, but its location could not be saved. You may need to select it again next time.",L"La ROM es válida, pero no se pudo guardar su ubicación. Puede que debas seleccionarla la próxima vez.",L"ROMは有効ですが、場所を保存できませんでした。次回は選び直してください。");break;
 case Error::Dialog:text=label(L"The file picker could not open. You can also start the game with your ROM path as an argument.",L"No se pudo abrir el selector. También puedes iniciar el juego indicando la ruta de tu ROM como argumento.",L"ファイル選択を開けません。ROMのパスを引数にして起動できます。");break;
 }MessageBoxW(nullptr,text,label(L"The Quest of Ki - ROM",L"Quest of Ki - ROM",L"カイの冒険 - ROM"),MB_OK|MB_ICONINFORMATION|MB_SETFOREGROUND);}
inline bool confirmEquivalent(){return MessageBoxW(nullptr,label(L"This ROM has equivalent PRG/CHR data but a different iNES header. It is not the exact tested file. Try it experimentally? Compatibility is not guaranteed. Its profiles are stored separately.",L"Esta ROM tiene los mismos datos PRG/CHR, pero una cabecera iNES distinta. No es el archivo exacto probado. ¿Quieres intentarlo experimentalmente? No se garantiza compatibilidad. Sus perfiles se guardan por separado.",L"PRG/CHRは同一ですが、iNESヘッダーが異なります。確認済みのファイルではありません。試験的に使用しますか？動作は保証されません。プロフィールは別に保存されます。"),label(L"Experimental equivalent ROM",L"ROM equivalente experimental",L"試験用の同一内容ROM"),MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING|MB_SETFOREGROUND)==IDYES;}
inline std::optional<Path> nativePick(const Path& initial){if(MessageBoxW(nullptr,compatibleRomPrompt(),label(L"Required ROM - The Quest of Ki",L"ROM requerida - The Quest of Ki",L"必要なROM - カイの冒険"),MB_OKCANCEL|MB_ICONINFORMATION|MB_SETFOREGROUND)!=IDOK)return {};std::vector<wchar_t> buf(32768);std::wstring dir=initial.wstring();OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.lpstrFile=buf.data();ofn.nMaxFile=DWORD(buf.size());ofn.lpstrTitle=label(L"Select Ki no Bouken (Japan) - original .nes",L"Selecciona Ki no Bouken (Japan) - .nes original",L"Ki no Bouken (Japan) - オリジナル .nes を選択");
 ofn.lpstrFilter=label(L"NES ROM (*.nes)\0*.nes\0All files (*.*)\0*.*\0\0",L"ROM NES (*.nes)\0*.nes\0Todos los archivos (*.*)\0*.*\0\0",L"NES ROM (*.nes)\0*.nes\0すべてのファイル (*.*)\0*.*\0\0");ofn.nFilterIndex=1;ofn.lpstrInitialDir=dir.empty()?nullptr:dir.c_str();ofn.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT|OFN_HIDEREADONLY;ofn.lpstrDefExt=L"nes";
 if(GetOpenFileNameW(&ofn))return Path(buf.data());if(CommDlgExtendedError())notify(Error::Dialog);return {};
}
}
