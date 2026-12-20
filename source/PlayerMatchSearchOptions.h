#pragma once

// Verified against EXE SHA256 7f2b68727023ce9f4554b47f5442dad9dfb38c8a9b778f2aa758469e2c2d60ed.
// 0x4E5040 constructs SW_UI_Online_SetOption, not the session results list.
// Native mode at +0x1B8: 3 = Quick Match, 5 = Search Session.
// The builder sets the FINAL count at +0x1C4 to 2 / 4 respectively.
// Selection at +0x1CC is updated each frame by existing hook 0x4E45F0.
namespace PlayerMatchSearchOptionsAccessibility {

static int gMode=0;
static void* gMovie=nullptr;
static void* gOwner=nullptr;
static int gLastSelected=-1;
static std::wstring gTitle;
static std::wstring gNames[3],gValues[3],gButton,gLastSpeech;

void ResetSpeechCache() {
    gMode=0;
    gMovie=nullptr;
    gOwner=nullptr;
    gLastSelected=-1;
    gTitle.clear();
    gButton.clear();
    gLastSpeech.clear();
    for (int i=0;i<3;++i) {
        gNames[i].clear();
        gValues[i].clear();
    }
}

static int OptionCount() { return gMode==3 ? 1 : gMode==5 ? 3 : (gMode==1 || gMode==2) ? 2 : 0; }

static int ParseIndex(const char* path,const char* prefix) {
    if (!path || !prefix) return -1;
    const size_t n=std::strlen(prefix);
    if (std::strncmp(path,prefix,n)!=0) return -1;
    // These verified branches only have single-digit panel indices.
    if (path[n]<'0' || path[n]>'2' || path[n+1]!='\0') return -1;
    return path[n]-'0';
}

static std::wstring NativeText(const char* text,bool localized) {
    if (!text || !*text) return L"";
    if (localized) {
        auto value=T7Loc::Resolve(text);
        if (!value.empty()) return value;
    }
    return T7Loc::ToWide(text);
}

static bool CacheValue(uintptr_t caller,const char* path,const char* text,
                       void* movie,bool localized) {
    if (!gMode || movie!=gMovie) return false;
    if (caller!=0x004E34FD && caller!=0x004E351E) return false;
    const int index=ParseIndex(path,"$PanelValue");
    if (index<0 || index>=OptionCount()) return false;
    gValues[index]=NativeText(text,localized);
    // Population and left/right refresh can call several renderers. Read
    // the finished selection once at the end of the native input handler.
    return true;
}

bool HandleRenderer(uintptr_t caller,const char* path,const char* text,void* movie) {
    if (!path) return false;
    const int mode=caller==0x004E544F ? 3 : caller==0x004E5105 ? 5 :
                   caller==0x004E569E ? 1 : caller==0x004E5567 ? 2 : 0;
    if (mode && std::strcmp(path,"$Title1")==0) {
        ResetSpeechCache();
        gMode=mode;
        gMovie=movie;
        return true;
    }
    if (!gMode || movie!=gMovie) return false;
    // Ranked setup has two native branches, each with two option rows and
    // the Begin Search button. Route before the old bulk-heading readers.
    if (gMode==1 || gMode==2) {
        const bool a=gMode==1;
        if (caller==(a ? 0x004E56C5u : 0x004E558Eu) && std::strcmp(path,"$Title2")==0) {
            gTitle=NativeText(text,true);
            return true;
        }
        for (int i=0;i<2;++i) {
            const uintptr_t r=a ? (i==0 ? 0x004E56ECu : 0x004E5713u) :
                                  (i==0 ? 0x004E55B5u : 0x004E55DCu);
            if (caller==r && ParseIndex(path,"$PanelName")==i) {
                gNames[i]=NativeText(text,true);
                return true;
            }
        }
        if (caller==(a ? 0x004E573Au : 0x004E5603u) && std::strcmp(path,"$Button")==0) {
            gButton=NativeText(text,true);
            return true;
        }
        return CacheValue(caller,path,text,movie,true);
    }
    const bool quick=gMode==3;
    if (caller==(quick ? 0x004E5476u : 0x004E512Cu) &&
        std::strcmp(path,"$Title2")==0) {
        gTitle=NativeText(text,true);
        return true;
    }
    if (caller==(quick ? 0x004E549Du : 0x004E519Au)) {
        const int index=ParseIndex(path,"$PanelName");
        if (index>=0 && index<OptionCount()) {
            gNames[index]=NativeText(text,true);
            return true;
        }
    }
    if (caller==(quick ? 0x004E54C4u : 0x004E5205u) &&
        std::strcmp(path,"$Button")==0) {
        gButton=NativeText(text,true);
        return true;
    }
    return CacheValue(caller,path,text,movie,true);
}

bool HandleText(uintptr_t caller,const char* path,const char* text,void* movie) {
    return CacheValue(caller,path,text,movie,false);
}

static bool IsSearchMode(void* self) {
    if (!self) return false;
    const int mode=*reinterpret_cast<const int*>((const BYTE*)self+0x1B8);
    return mode==1 || mode==2 || mode==3 || mode==5;
}

void ObserveCursor(void* self) {
    if (!self || !gMode) return;
    const BYTE* p=static_cast<const BYTE*>(self);
    const int mode=*reinterpret_cast<const int*>(p+0x1B8);
    void* movie=*reinterpret_cast<void* const*>(p+0x20);
    if (mode!=gMode || movie!=gMovie) return;
    const int count=*reinterpret_cast<const int*>(p+0x1C4);
    const int index=*reinterpret_cast<const int*>(p+0x1CC);
    const int options=OptionCount();
    if (count!=options+1 || index<0 || index>=count) return;
    if (self!=gOwner) {
        gOwner=self;
        gLastSelected=-1;
        gLastSpeech.clear();
    }
    std::wstring speech;
    if (index==options) {
        speech=gButton;
    } else {
        speech=gNames[index];
        if (speech.empty()) return;
        if (!gValues[index].empty()) speech+=L", "+gValues[index];
    }
    if (speech.empty() || (index==gLastSelected && speech==gLastSpeech)) return;
    const bool entering=gLastSelected<0;
    gLastSelected=index;
    gLastSpeech=speech;
    if (entering && !gTitle.empty()) speech=gTitle+L". "+speech;
    T7Speech::SayInterrupt(speech.c_str());
}
}
