// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
#include <cstdint>
#include <cwchar>
#include <string>
#include <string_view>
#include <vector>

namespace YR::Input {
inline std::wstring Search_Normalize(std::wstring_view text)
{
    std::wstring result;
    result.reserve(text.size());
    for (wchar_t c : text) {
        if (c>=0xff01 && c<=0xff5e) c-=0xfee0;
        if (c>=L'A' && c<=L'Z') c+=L'a'-L'A';
        if ((c>=L'a' && c<=L'z') || (c>=L'0' && c<=L'9') ||
            (c>=0x80 && c!=0x3000 && c!=0x3001 && c!=0x3002 && c!=0x3010 && c!=0x3011)) result+=c;
    }
    return result;
}
struct PinyinText { std::wstring full,initials,alternate,alternateInitials; };
class PinyinConverter {
    using Open=void* (__cdecl*)(const wchar_t*,int32_t,int32_t,const wchar_t*,int32_t,void*,int32_t*);
    using Convert=void (__cdecl*)(const void*,wchar_t*,int32_t*,int32_t,int32_t,int32_t*,int32_t*);
    using Close=void (__cdecl*)(void*);
    HMODULE library{};
    void* converter{};
    Convert convert{};
    Close close{};
    std::wstring buffer;
public:
    explicit PinyinConverter(bool enabled=true) {
        if (!enabled) return;
        library=LoadLibraryExW(L"icu.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!library) return;
        auto open=reinterpret_cast<Open>(GetProcAddress(library,"utrans_openU"));
        convert=reinterpret_cast<Convert>(GetProcAddress(library,"utrans_transUChars"));
        close=reinterpret_cast<Close>(GetProcAddress(library,"utrans_close"));
        if (open && convert && close) {
            int32_t status=0;
            converter=open(L"Han-Latin; Latin-ASCII; Lower",-1,0,nullptr,0,nullptr,&status);
            if (status>0 && converter) { close(converter); converter=nullptr; }
        }
    }
    PinyinConverter(const PinyinConverter&)=delete;
    PinyinConverter& operator=(const PinyinConverter&)=delete;
    ~PinyinConverter() {
        if (converter) close(converter);
        if (library) FreeLibrary(library);
    }
    bool Available() const noexcept { return converter!=nullptr; }
    PinyinText Index(std::wstring_view text) {
        PinyinText result;
        if (!converter || text.empty() || text.size()>2048) return result;
        buffer.assign(text);
        const int32_t capacity=int32_t((text.size()+1)*16);
        buffer.resize(capacity);
        int32_t length=int32_t(text.size()),end=length,status=0;
        convert(converter,buffer.data(),&length,capacity,0,&end,&status);
        if (status>0 || length<0 || length>=capacity) return result;
        std::wstring latin(buffer.data(),length);
        bool start=true;
        for (const auto c : latin) {
            if (c>=L'a' && c<=L'z') {
                result.full+=c;
                if (start) result.initials+=c;
                start=false;
            } else if (c>=L'0' && c<=L'9') {
                result.full+=c;
                if (start) result.initials+=c;
                start=false;
            } else start=true;
        }
        result.alternate=result.full;
        struct Reading { const wchar_t* han; const wchar_t* from; const wchar_t* to; };
        static constexpr Reading readings[]{
            {L"\u91cd\u65b0",L"zhongxin",L"chongxin"},
            {L"\u91cd\u7f6e",L"zhongzhi",L"chongzhi"},
            {L"\u91cd\u5efa",L"zhongjian",L"chongjian"},
            {L"\u91cd\u590d",L"zhongfu",L"chongfu"},
            {L"\u91cd\u9009",L"zhongxuan",L"chongxuan"}
        };
        for (const auto& reading : readings) {
            if (text.find(reading.han)==text.npos) continue;
            size_t at=0;
            while ((at=result.alternate.find(reading.from,at))!=result.alternate.npos) {
                result.alternate.replace(at,std::wcslen(reading.from),reading.to);
                at+=std::wcslen(reading.to);
            }
            at=0;
            while ((at=latin.find(L"zhong ",at))!=latin.npos) { latin.replace(at,6,L"chong "); at+=6; }
        }
        start=true;
        for (const auto c : latin) {
            if ((c>=L'a' && c<=L'z') || (c>=L'0' && c<=L'9')) {
                if (start) result.alternateInitials+=c;
                start=false;
            } else start=true;
        }
        return result;
    }
};
struct SearchTerm {
    std::wstring text,phonetic;
    explicit SearchTerm(std::wstring_view value) : text(Search_Normalize(value)),phonetic(text) {
        for (auto& c : phonetic) if (c==L'v') c=L'u';
    }
};
struct SearchEntry {
    std::wstring name,id,key;
    PinyinText pinyin;
    void Set_Name(std::wstring_view display,std::wstring_view unique,PinyinConverter& converter) {
        name=Search_Normalize(display); id=Search_Normalize(unique); pinyin=converter.Index(display);
    }
    void Set_Key(std::wstring_view value) { key=Search_Normalize(value); }
    int Rank(const SearchTerm& term) const {
        const std::wstring_view query=term.text,phonetic=term.phonetic;
        if (query.empty()) return 0;
        if (name==query || id==query) return 0;
        if (name.find(query)!=name.npos || id.find(query)!=id.npos || key.find(query)!=key.npos) return 1;
        if (pinyin.full.find(phonetic)!=pinyin.full.npos || pinyin.alternate.find(phonetic)!=pinyin.alternate.npos) return 2;
        if (pinyin.initials.find(phonetic)!=pinyin.initials.npos || pinyin.alternateInitials.find(phonetic)!=pinyin.alternateInitials.npos) return 3;
        return -1;
    }
};
}
