#pragma once
#include <string>
#include <cwctype>
#include "ModLanguage.h"

// Speech-only decoder for Tekken 7 Command List markup.
// It never changes game memory and deliberately leaves opaque command-image
// tokens ($03..$34 / GAIJI resources) semantically unnamed until proven.
namespace PracticeCommandText {
inline std::wstring Label(const std::wstring& token) {
    // Exact controller/help glyph identifiers present in the checked EXE.
    if(token==L"a") return T7_TEXT(L"A button",L"Przycisk A");
    if(token==L"b") return T7_TEXT(L"B button",L"Przycisk B");
    if(token==L"x") return T7_TEXT(L"X button",L"Przycisk X");
    if(token==L"y") return T7_TEXT(L"Y button",L"Przycisk Y");
    if(token==L"lb") return T7_TEXT(L"Left bumper",L"Lewy bumper");
    if(token==L"rb") return T7_TEXT(L"Right bumper",L"Prawy bumper");
    if(token==L"lt") return T7_TEXT(L"Left trigger",L"Lewy spust");
    if(token==L"rt") return T7_TEXT(L"Right trigger",L"Prawy spust");
    if(token==L"ls") return T7_TEXT(L"Left stick",L"Lewy drążek");
    if(token==L"rs") return T7_TEXT(L"Right stick",L"Prawy drążek");
    if(token==L"lsb") return T7_TEXT(L"Left stick press",L"Naciśnięcie lewego drążka");
    if(token==L"rsb") return T7_TEXT(L"Right stick press",L"Naciśnięcie prawego drążka");
    if(token==L"menu") return T7_TEXT(L"Menu button",L"Przycisk menu");
    if(token==L"view") return T7_TEXT(L"View button",L"Przycisk widoku");
    if(token==L"save") return T7_TEXT(L"Save",L"Zapis");
    if(token==L"updown") return T7_TEXT(L"Up or down",L"Góra lub dół");
    if(token==L"leftright") return T7_TEXT(L"Left or right",L"Lewo lub prawo");
    if(token==L"arrow_all") return T7_TEXT(L"Any direction",L"Dowolny kierunek");
    if(token==L"up") return T7_TEXT(L"Up",L"Góra");
    if(token==L"down") return T7_TEXT(L"Down",L"Dół");
    if(token==L"left") return T7_TEXT(L"Left",L"Lewo");
    if(token==L"right") return T7_TEXT(L"Right",L"Prawo");
    if(token==L"decide") return T7_TEXT(L"Confirm",L"Potwierdź");
    if(token==L"cancel") return T7_TEXT(L"Cancel",L"Anuluj");

    // The supported EXE's native 64-entry formatter table maps screw> to
    // $ART_SCREW and rs> to $RS.  Keep those two meanings separate.
    if(token==L"screw") return T7_TEXT(L"Tailspin",L"Obrót w powietrzu");
    if(token==L"power") return L"Power Crush";
    if(token==L"homing") return T7_TEXT(L"Homing",L"Atak śledzący");
    if(token==L"wallbound") return T7_TEXT(L"Wall Bound",L"Odbicie od ściany");
    if(token==L"rageart") return L"Rage Art";
    if(token==L"ragedrive") return L"Rage Drive";
    if(token==L"infinity") return T7_TEXT(L"Infinite",L"Nieskończoność");
    if(token==L"wall") return T7_TEXT(L"Wall stage",L"Arena ze ścianami");
    if(token==L"wallbreak") return T7_TEXT(L"Wall break",L"Zniszczenie ściany");
    if(token==L"balcony") return T7_TEXT(L"Balcony break",L"Zniszczenie balkonu");
    if(token==L"floor") return T7_TEXT(L"Floor break",L"Zniszczenie podłogi");
    if(token==L"assist") return T7_TEXT(L"Assist",L"Asysta");
    if(token==L"gold") return T7_TEXT(L"Gold",L"Złoto");
    if(token==L"trophy") return T7_TEXT(L"Tournament",L"Turniej");
    if(token==L"difficulty") return T7_TEXT(L"Difficulty",L"Poziom trudności");
    if(token==L"home") return T7_TEXT(L"Xbox button",L"Przycisk Xbox");
    if(token==L"new") return T7_TEXT(L"New",L"Nowe");
    if(token==L"default" || token==L"cmark") return T7_TEXT(L"Default",L"Domyślne");
    return L"";
}


inline std::wstring UpperAscii(std::wstring value) {
    for(auto& c:value) {
        if(c>=L'a' && c<=L'z') c=(wchar_t)(c-L'a'+L'A');
    }
    return value;
}

// Named Scaleform classes exported by the game's gfxgaijilib. Numeric
// classes such as $03..$34 deliberately stay unnamed until their visual
// meaning is proven from commandimage_struct or the matching asset.
inline std::wstring ImageLabel(const std::wstring& rawSrc) {
    const auto src=UpperAscii(rawSrc);

    // Xbox-style named glyphs present in gfxgaijilib.
    if(src==L"$A") return T7_TEXT(L"A button",L"Przycisk A");
    if(src==L"$B") return T7_TEXT(L"B button",L"Przycisk B");
    if(src==L"$X") return T7_TEXT(L"X button",L"Przycisk X");
    if(src==L"$Y") return T7_TEXT(L"Y button",L"Przycisk Y");
    if(src==L"$LB") return T7_TEXT(L"Left bumper",L"Lewy bumper");
    if(src==L"$RB") return T7_TEXT(L"Right bumper",L"Prawy bumper");
    if(src==L"$LT") return T7_TEXT(L"Left trigger",L"Lewy spust");
    if(src==L"$RT") return T7_TEXT(L"Right trigger",L"Prawy spust");
    if(src==L"$LS") return T7_TEXT(L"Left stick",L"Lewy drążek");
    if(src==L"$RS") return T7_TEXT(L"Right stick",L"Prawy drążek");
    // The native token table maps <#lsb>/<#rsb> to $L/$R respectively.
    if(src==L"$L") return T7_TEXT(L"Left stick press",L"Naciśnięcie lewego drążka");
    if(src==L"$R") return T7_TEXT(L"Right stick press",L"Naciśnięcie prawego drążka");
    if(src==L"$MENU") return T7_TEXT(L"Menu button",L"Przycisk menu");
    if(src==L"$VIEW") return T7_TEXT(L"View button",L"Przycisk widoku");
    if(src==L"$DIRECTIONAL") return T7_TEXT(L"D-pad",L"Krzyżak");
    if(src==L"$UP_DOWN") return T7_TEXT(L"Up or down",L"Góra lub dół");
    if(src==L"$LEFT_RIGHT") return T7_TEXT(L"Left or right",L"Lewo lub prawo");

    // PlayStation-style named glyphs present in the same library.
    if(src==L"$CIRCLE") return T7_TEXT(L"Circle button",L"Przycisk kółko");
    if(src==L"$SQUARE") return T7_TEXT(L"Square button",L"Przycisk kwadrat");
    if(src==L"$TRIANGLE") return T7_TEXT(L"Triangle button",L"Przycisk trójkąt");
    if(src==L"$X_PS4") return T7_TEXT(L"Cross button",L"Przycisk krzyżyk");
    if(src==L"$L1") return T7_TEXT(L"L1 button",L"Przycisk L1");
    if(src==L"$R1") return T7_TEXT(L"R1 button",L"Przycisk R1");
    if(src==L"$L2") return T7_TEXT(L"L2 button",L"Przycisk L2");
    if(src==L"$R2") return T7_TEXT(L"R2 button",L"Przycisk R2");
    if(src==L"$L3") return T7_TEXT(L"Left stick press",L"Naciśnięcie lewego drążka");
    if(src==L"$R3") return T7_TEXT(L"Right stick press",L"Naciśnięcie prawego drążka");
    if(src==L"$OPTIONS") return T7_TEXT(L"Options button",L"Przycisk Options");
    if(src==L"$TOUCH") return T7_TEXT(L"Touch pad",L"Panel dotykowy");
    if(src==L"$DIRECTIONAL_PS4") return T7_TEXT(L"D-pad",L"Krzyżak");
    if(src==L"$UP_DOWN_PS4") return T7_TEXT(L"Up or down",L"Góra lub dół");
    if(src==L"$LEFT_RIGHT_PS4") return T7_TEXT(L"Left or right",L"Lewo lub prawo");
    if(src==L"$LS_PS4") return T7_TEXT(L"Left stick",L"Lewy drążek");
    if(src==L"$RS_PS4") return T7_TEXT(L"Right stick",L"Prawy drążek");

    // Explicitly named Tekken move-property art classes from gfxgaijilib.
    if(src==L"$ART_HOMING") return T7_TEXT(L"Homing",L"Atak śledzący");
    if(src==L"$ART_POWERCRASH") return L"Power Crush";
    if(src==L"$ART_SCREW") return T7_TEXT(L"Tailspin",L"Obrót w powietrzu");
    if(src==L"$ART_WALLBOUND") return T7_TEXT(L"Wall Bound",L"Odbicie od ściany");
    if(src==L"$ART_RAGEARTS") return L"Rage Art";
    if(src==L"$ART_RAGEDRIVE") return L"Rage Drive";

    // Additional explicitly named classes from the same native token table.
    if(src==L"$GMK_INFINITY") return T7_TEXT(L"Infinite",L"Nieskończoność");
    if(src==L"$GMK_WALL_STAGE") return T7_TEXT(L"Wall stage",L"Arena ze ścianami");
    if(src==L"$GMK_WALL_BREAK") return T7_TEXT(L"Wall break",L"Zniszczenie ściany");
    if(src==L"$GMK_BALCONY_BREAK") return T7_TEXT(L"Balcony break",L"Zniszczenie balkonu");
    if(src==L"$GMK_FLOOR_BREAK") return T7_TEXT(L"Floor break",L"Zniszczenie podłogi");
    if(src==L"$ASSIST") return T7_TEXT(L"Assist",L"Asysta");
    if(src==L"$GOLD") return T7_TEXT(L"Gold",L"Złoto");
    if(src==L"$TOURNAMENT") return T7_TEXT(L"Tournament",L"Turniej");
    if(src==L"$TOURNAMENT_20PT") return T7_TEXT(L"Tournament, 20 points",L"Turniej, 20 punktów");
    if(src==L"$NEW") return T7_TEXT(L"New",L"Nowe");
    if(src==L"$DEFAULT") return T7_TEXT(L"Default",L"Domyślne");
    if(src==L"$DIFFICULTY") return T7_TEXT(L"Difficulty",L"Poziom trudności");
    if(src==L"$SAVE") return T7_TEXT(L"Save",L"Zapis");
    if(src==L"$XBOX") return T7_TEXT(L"Xbox button",L"Przycisk Xbox");
    return L"";
}

inline bool NativeImageIsDecorative(const std::wstring& rawSrc) {
    const auto src=UpperAscii(rawSrc);
    // Native command-image parser 0x140321F80 explicitly bypasses these
    // classes before it searches commandimage_struct records.
    return src==L"$01" || src==L"$02" || src==L"$35" ||
           src==L"$TRIANGLE_RIGHT" || src==L"$TRIANGLE_LEFT";
}

inline bool DecodeImageTag(const std::wstring& text,size_t i,size_t& next,std::wstring& speech) {
    static const wchar_t* prefixes[]={L"<img src='",L"<img src=\""};
    for(const wchar_t* prefix:prefixes) {
        const std::wstring p(prefix);
        if(text.compare(i,p.size(),p)!=0) continue;
        const wchar_t quote=p.back();
        const size_t valueStart=i+p.size();
        const size_t valueEnd=text.find(quote,valueStart);
        if(valueEnd==std::wstring::npos) return false;
        const size_t tagEnd=text.find(L'>',valueEnd+1);
        if(tagEnd==std::wstring::npos) return false;
        const std::wstring src=text.substr(valueStart,valueEnd-valueStart);
        next=tagEnd+1;
        if(NativeImageIsDecorative(src)) {speech.clear();return true;}
        speech=ImageLabel(src);
        if(speech.empty() && !src.empty()) speech=T7_TEXT(L"symbol ",L"symbol ")+src;
        return true;
    }
    return false;
}

inline void AppendSpace(std::wstring& out) {
    if(!out.empty() && !std::iswspace(out.back())) out+=L' ';
}

inline std::wstring Decode(const std::wstring& text) {
    std::wstring out;
    for(size_t i=0;i<text.size();) {
        if(text[i]==L'<') {
            size_t next=i;
            std::wstring imageSpeech;
            if(DecodeImageTag(text,i,next,imageSpeech)) {
                if(!imageSpeech.empty()) {
                    AppendSpace(out);
                    out+=imageSpeech;
                    if(next<text.size()) out+=L' ';
                }
                i=next;
                continue;
            }
        }
        if(text[i]==L'<' && i+2<text.size() && text[i+1]==L'#') {
            const auto end=text.find(L'>',i+2);
            if(end!=std::wstring::npos) {
                const auto token=text.substr(i+2,end-(i+2));
                auto label=Label(token);
                AppendSpace(out);
                if(!label.empty()) out+=label;
                else out+=T7_TEXT(L"symbol ",L"symbol ")+token;
                if(end+1<text.size()) out+=L' ';
                i=end+1;
                continue;
            }
        }
        if(text[i]==L'<') {
            const auto end=text.find(L'>',i+1);
            if(end!=std::wstring::npos) {
                if(text.compare(i,3,L"<br")==0 || text.compare(i,4,L"<br/")==0) {
                    if(!out.empty() && out.back()!=L'.') out+=L'.';
                    out+=L' ';
                }
                i=end+1;
                continue;
            }
        }
        if(text.compare(i,6,L"&nbsp;")==0) {out+=L' ';i+=6;continue;}
        if(text.compare(i,5,L"&amp;")==0) {out+=L'&';i+=5;continue;}
        if(text.compare(i,6,L"&quot;")==0) {out+=L'\"';i+=6;continue;}
        out+=text[i++];
    }
    // Collapse whitespace introduced around glyph tokens/markup.
    std::wstring clean;
    bool space=false;
    for(wchar_t c:out) {
        if(std::iswspace(c)) {space=!clean.empty();continue;}
        if(space && !clean.empty() && clean.back()!=L' ' && c!=L',' && c!=L'.') clean+=L' ';
        clean+=c;space=false;
    }
    while(!clean.empty() && std::iswspace(clean.back())) clean.pop_back();
    return clean;
}
}
