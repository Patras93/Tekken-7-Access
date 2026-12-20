#include "ModLanguage.h"
#include "ModVersion.h"
#pragma once
#include <string>
namespace InitStatus {
struct Report {
    unsigned attempted=0,ready=0;
    std::wstring failed;
    void Add(const wchar_t* name,bool ok){
        ++attempted;if(ok){++ready;return;}
        if(!failed.empty())failed+=L", ";failed+=name;
    }
    std::wstring Message()const{
        if(failed.empty())return T7_TEXT(L"Tekken Accessibility " T7_VERSION_W L" loaded.",L"Tekken Accessibility " T7_VERSION_W L" uruchomione.");
        return T7_TEXT(L"Tekken Accessibility " T7_VERSION_W L". Partial accessibility. Failed: ",L"Tekken Accessibility " T7_VERSION_W L". Częściowa dostępność. Nie uruchomiono: ")+failed+L".";
    }
};
}
