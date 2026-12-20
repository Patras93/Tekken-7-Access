#pragma once
#include <Windows.h>
#include <set>
#include <mutex>
#include "ModLanguage.h"
#include "NativePolish.h"
namespace LanguageRuntime {
inline std::wstring folder;
inline void Init(){
    wchar_t buffer[32768]{};
    const auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",buffer,32768);
    if(!n||n>=32768)return;
    folder=std::wstring(buffer)+L"\\TekkenAccessibility";
    CreateDirectoryW(folder.c_str(),nullptr);
    ModLanguage::polish.store(GetPrivateProfileIntW(L"Speech",L"Polish",0,(folder+L"\\settings.ini").c_str())==1);
}
inline bool Toggle(){
    const bool value=!ModLanguage::polish.load();ModLanguage::polish.store(value);
    return !folder.empty()&&WritePrivateProfileStringW(L"Speech",L"Polish",value?L"1":L"0",(folder+L"\\settings.ini").c_str());
}
inline void Missing(const char* key){
    if(folder.empty()||!key||!*key)return;
    // Only localization identifiers, never player names or resolved/private text.
    const size_t n=strnlen_s(key,160);if(n==160)return;
    for(size_t i=0;i<n;++i)if(!((key[i]>='a'&&key[i]<='z')||(key[i]>='A'&&key[i]<='Z')||(key[i]>='0'&&key[i]<='9')||key[i]=='_'||key[i]=='-'))return;
    static std::mutex mutex;static std::set<std::string> seen;
    std::lock_guard<std::mutex> lock(mutex);
    if(seen.size()>=2000||!seen.insert(key).second)return;
    const auto path=folder+L"\\untranslated-keys.txt";
    HANDLE file=CreateFileW(path.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return;
    LARGE_INTEGER size{};if(GetFileSizeEx(file,&size)&&size.QuadPart<1024*1024){
        const std::string line=std::string(key)+"\r\n";DWORD wrote=0;WriteFile(file,line.data(),(DWORD)line.size(),&wrote,nullptr);
    }
    CloseHandle(file);
}
inline std::wstring Native(const char* key,const std::wstring& en){
    const auto pl=NativePolish::Find(en);
    if(pl)return ModLanguage::Span(en,pl);
    if(!en.empty())Missing(key);
    return en;
}
}
