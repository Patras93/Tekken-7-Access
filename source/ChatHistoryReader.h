#pragma once
#include "ModLanguage.h"
#include <cstdint>
#include <cstddef>
#include <deque>
#include <string>
#include <cstring>
#include <limits>

// SW_UI_ChatWindow native/DoABC evidence:
// _root.AddComment receives six String arguments. AddComment method 262
// writes argument 2 to DT_PL_Name and argument 3 to DT_Comment.
// Native scroll actions move pixels, not a selected-message index. This cache
// supplies an independent accessibility history cursor over actual messages.
// It must never be presented as the visually selected/visible message.
namespace ChatHistoryReader {
constexpr std::uintptr_t ADD_INVOKE_RVA=0x00450DE0;
constexpr std::uintptr_t SIMPLE_INVOKE_RVA=0x00450D10;
constexpr std::uintptr_t ADD_RETURN=0x00488391;
constexpr std::uintptr_t UP_RETURN=0x00488822;
constexpr std::uintptr_t DOWN_RETURN=0x004886B2;
constexpr std::uintptr_t CLEAR_RETURN=0x0048895B;
constexpr std::size_t LIMIT=100;
constexpr unsigned ARGUMENT_COUNT=6;
constexpr unsigned SENDER_ARGUMENT=2;
constexpr unsigned MESSAGE_ARGUMENT=3;
inline bool IsAdd(std::uintptr_t caller,const char* method,unsigned count) {
    return caller==ADD_RETURN&&method&&std::strcmp(method,"_root.AddComment")==0&&count==ARGUMENT_COUNT;
}
inline int ScrollDirection(std::uintptr_t caller,const char* method) {
    if(!method)return 0;
    if(caller==UP_RETURN&&std::strcmp(method,"_root.UpScroll")==0)return -1;
    if(caller==DOWN_RETURN&&std::strcmp(method,"_root.DownScroll")==0)return 1;
    return 0;
}
inline bool IsClear(std::uintptr_t caller,const char* method) {
    return caller==CLEAR_RETURN&&method&&std::strcmp(method,"_root.ClearAllComments")==0;
}

// Native 0x4881F3..0x48837A assigns type 6 and a direct UTF-8 pointer
// to each AddComment GFx record. The managed/string-wide forms are NOT
// assumed compatible. All memory access goes through the caller's checked
// reader (e.g. ReadProcessMemory); this helper never dereferences game memory.
template<class Read>
bool ReadStringArgument(std::uintptr_t args,unsigned count,unsigned index,
                        std::size_t maxBytes,Read read,std::string& text) {
    text.clear();
    if(!args||count!=ARGUMENT_COUNT||index>=count||maxBytes==0||maxBytes>16384)return false;
    constexpr auto maxAddress=(std::numeric_limits<std::uintptr_t>::max)();
    const auto offset=static_cast<std::uintptr_t>(index)*48;
    if(args>maxAddress-offset-40)return false;
    std::uint32_t type=0;
    std::uintptr_t pointer=0;
    if(!read(args+offset+24,&type,sizeof(type))||type!=6||
       !read(args+offset+32,&pointer,sizeof(pointer))||!pointer||pointer>maxAddress-maxBytes)return false;
    for(std::size_t i=0;i<=maxBytes;++i) {
        char value=0;
        if(!read(pointer+i,&value,1)){text.clear();return false;}
        if(!value)return true;
        if(i==maxBytes){text.clear();return false;}
        text+=value;
    }
    text.clear();return false;
}
template<class Read>
bool ReadAddArguments(std::uintptr_t args,unsigned count,Read read,
                      std::string& sender,std::string& message) {
    sender.clear();message.clear();
    std::string nativeSender,nativeMessage;
    if(!ReadStringArgument(args,count,SENDER_ARGUMENT,1024,read,nativeSender)||
       !ReadStringArgument(args,count,MESSAGE_ARGUMENT,16384,read,nativeMessage)||nativeMessage.empty())return false;
    sender=nativeSender;message=nativeMessage;return true;
}
struct Message {std::wstring sender,text;};
struct Cache {
    std::uintptr_t owner=0;
    std::deque<Message> messages;
    int cursor=-1;
    bool emptyAnnounced=false;
    void Reset(std::uintptr_t movie=0) {
        owner=movie;messages.clear();cursor=-1;emptyAnnounced=false;
    }
    void Bind(std::uintptr_t movie) {if(movie!=owner)Reset(movie);}
    bool Add(std::uintptr_t movie,const std::wstring& sender,const std::wstring& text) {
        if(!movie||text.empty()||sender.size()>256||text.size()>4096)return false;
        Bind(movie);
        messages.push_back({sender,text});emptyAnnounced=false;
        if(messages.size()>LIMIT) {
            messages.pop_front();
            // Keep browsing the same actual entry after bounded eviction.
            if(cursor>0)--cursor;
            else if(cursor==0)cursor=-1; // evicted; next real action restarts at latest
        }
        return true;
    }
    // Native ClearAllComments is the authoritative history clear, including
    // same-address room/movie reuse. Closing input only resets browsing.
    void Clear(std::uintptr_t movie) {
        if(!movie)return;
        Reset(movie);
    }
    void Close(std::uintptr_t movie) {
        if(!movie||movie!=owner)return;
        cursor=-1;emptyAnnounced=false;
    }
    std::wstring Current() const {
        if(cursor<0||cursor>=static_cast<int>(messages.size()))return {};
        const auto& item=messages[static_cast<std::size_t>(cursor)];
        std::wstring speech=item.sender.empty()?item.text:item.sender+L": "+item.text;
        speech+=T7_TEXT(L". Message ",L". Wiadomość ")+std::to_wstring(cursor+1)
            +T7_TEXT(L" of ",L" z ")+std::to_wstring(messages.size())+L".";
        return speech;
    }
    std::wstring Scroll(std::uintptr_t movie,int direction) {
        if(!movie||(direction!=-1&&direction!=1))return {};
        Bind(movie);
        if(messages.empty()) {
            if(emptyAnnounced)return {};
            emptyAnnounced=true;
            return T7_TEXT(L"No captured chat messages.",L"Brak przechwyconych wiadomości czatu.");
        }
        if(cursor<0)cursor=static_cast<int>(messages.size())-1;
        else {
            const int next=cursor+direction;
            if(next<0||next>=static_cast<int>(messages.size()))return {};
            cursor=next;
        }
        return Current();
    }
};
}
