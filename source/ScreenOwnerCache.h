#pragma once
#include <cstdint>

namespace ScreenOwnerCache {
constexpr int kUnset=-999;

class OwnerToken {
public:
    bool Changed(uintptr_t owner) {
        if(!owner) return false;
        if(owner_==owner) return false;
        owner_=owner;
        return true;
    }
    void Reset() { owner_=0; }
    uintptr_t Owner() const { return owner_; }
private:
    uintptr_t owner_=0;
};

class Selection {
public:
    bool Accept(uintptr_t owner,int index) {
        if(!owner) return false;
        if(owner_!=owner) {
            owner_=owner;
            last_=kUnset;
        }
        if(last_==index) return false;
        last_=index;
        return true;
    }
    void Reset() {
        owner_=0;
        last_=kUnset;
    }
    uintptr_t Owner() const { return owner_; }
    int Last() const { return last_; }
private:
    uintptr_t owner_=0;
    int last_=kUnset;
};

class ModeSelection {
public:
    bool Accept(uintptr_t owner,int mode,int index) {
        if(!owner) return false;
        if(owner_!=owner) {
            owner_=owner;
            mode_=kUnset;
            last_=kUnset;
        }
        if(mode_!=mode) {
            mode_=mode;
            last_=kUnset;
        }
        if(last_==index) return false;
        last_=index;
        return true;
    }
    void Reset() {
        owner_=0;
        mode_=kUnset;
        last_=kUnset;
    }
    uintptr_t Owner() const { return owner_; }
    int Mode() const { return mode_; }
    int Last() const { return last_; }
private:
    uintptr_t owner_=0;
    int mode_=kUnset;
    int last_=kUnset;
};
}
