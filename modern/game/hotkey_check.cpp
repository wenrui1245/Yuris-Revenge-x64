// SPDX-License-Identifier: GPL-3.0-or-later
#include "hotkey_bindings.h"
#include "hotkey_search.h"
#include "hotkey_editor.h"
#include "hotkey_ids.h"
#include <cstdio>
#include <cstdlib>

namespace {
void Check(bool value,const char* label) {
    if (!value) { std::fprintf(stderr,"FAIL %s\n",label); std::exit(1); }
}
struct Command {
    const char* name;
    bool protects{};
    const char* Get_Unique_Name() const { return name; }
    bool PreventCombinationOverride(int) const { return protects; }
};
}
int main()
{
    using namespace YR::Input;
    for (int id : {IDC_KEY_HOTKEY,IDC_KEY_RESET_ALL,IDC_HK_SEARCH_CLEAR,IDC_HK_CLEAR,IDC_HK_RESET_ONE,IDC_HK_APPLY,IDOK})
        Check(Hotkey_Content_Button(id),"every content action selects the native YR close-button skin");
    Check(!Hotkey_Content_Button(IDC_HK_BACK) && !Hotkey_Content_Button(IDC_HK_CHANGED) && !Hotkey_Content_Button(IDC_HK_SHARED),
        "native sidebar return and checkboxes keep their own skin routing");
    int prompts=0,saves=0,choice=0;
    bool saved=false;
    auto prompt=[&] { ++prompts; return choice; };
    auto save=[&] { ++saves; return saved; };
    Check(Confirm_Hotkey_Exit(false,prompt,save) && prompts==0 && saves==0,"clean exit does not prompt or save");
    Check(!Confirm_Hotkey_Exit(true,prompt,save) && saves==1,"failed save keeps the page open");
    saved=true;
    Check(Confirm_Hotkey_Exit(true,prompt,save) && saves==2,"successful requested save permits exit");
    choice=1;
    Check(!Confirm_Hotkey_Exit(true,prompt,save) && saves==2,"keep editing and message-box Escape retain the draft");
    choice=2;
    Check(Confirm_Hotkey_Exit(true,prompt,save) && saves==2,"explicit discard exits without saving");
    choice=-1;
    Check(!Confirm_Hotkey_Exit(true,prompt,save) && saves==2,"failed or interrupted prompt cannot discard changes");
    Command a{"Alpha"},b{"Beta"},c{"Charlie"},hold{"Hold",true};
    Bindings<Command> bindings;
    bindings.Add_Index('A',&b);
    bindings.Add_Index('A',&a);
    bindings.Add_Index('A',&c);
    Check(bindings.Count()==3 && bindings.At('A')->size()==3,"shared key retains all commands");
    std::string sequence;
    auto first=bindings.Resolve('A','A');
    first.Each([&](const Command* command) { sequence+=command->name[0]; });
    Check(sequence=="ABC","shared commands execute in stable unique-name order");
    bindings.Add_Index('B',&b);
    Check(bindings.At('A')->size()==2 && bindings.Key(&b)=='B',"rebinding changes only the selected command");
    sequence.clear();
    first.Each([&](const Command* command) { sequence+=command->name[0]; bindings.Clear(); });
    Check(sequence=="ABC" && bindings.Count()==0,"dispatch snapshot survives clear and nested settings edits");
    bindings.Replace({{'A',&c},{'A',&b},{'A',&a},{'B',&a}});
    Check(bindings.Count()==3 && bindings.Key(&a)=='A',"bulk import keeps the first entry per command");
    Check(bindings.Remove_Command(&b) && bindings.At('A')->size()==2,"removing one shared binding keeps its peers");
    Check(bindings.Remove_Index('A') && bindings.Count()==0 && !bindings.Is_Present('A'),"removing a key clears its whole group");
    bindings.Add_Index('A',&hold);
    bindings.Add_Index('A',&a);
    bindings.Add_Index('A'|0x200,&b);
    sequence.clear();
    bindings.Resolve('A'|0x200,'A').Each([&](const Command* command) { sequence+=command->name[0]; });
    Check(sequence=="H","protected plain-key modifier semantics remain intact");
    bindings.Remove_Command(&hold);
    Check(bindings.Resolves(&b,'A'|0x200,'A') && !bindings.Resolves(&a,'A'|0x200,'A'),"exact modified key is independent of the plain binding");
    Check(!bindings.Add_Index(0,&a),"zero is not an executable key");

    PinyinConverter converter;
    SearchEntry entry;
    entry.Set_Name(L"\u653b\u51fb\u79fb\u52a8",L"AttackMove",converter);
    entry.Set_Key(L"Ctrl + A");
    Check(entry.Rank(SearchTerm(L"\u653b\u51fb"))==1,"Chinese name search");
    Check(entry.Rank(SearchTerm(L"ATTACK move"))==0,"case and separator independent English identifier search");
    Check(entry.Rank(SearchTerm(L"ctrl-a"))==1,"key combination search");
    Check(entry.Rank(SearchTerm(L"unrelated"))<0,"unrelated query has no result");
    if (converter.Available()) {
        Check(entry.Rank(SearchTerm(L"gongjiyidong"))==2,"full pinyin search");
        Check(entry.Rank(SearchTerm(L"gongji"))==2,"pinyin substring search");
        Check(entry.Rank(SearchTerm(L"gjyd"))==3,"pinyin initials search");
        entry.Set_Name(L"\u91cd\u65b0\u90e8\u7f72",L"Redeploy",converter);
        Check(entry.Rank(SearchTerm(L"chongxin"))==2 && entry.Rank(SearchTerm(L"cxb"))==3,"common polyphonic command aliases");
        std::puts("PASS system ICU pinyin and initials");
    } else std::puts("SKIP system ICU unavailable; name and identifier search remain enabled");
    PinyinConverter absent(false);
    entry.Set_Name(L"\u653b\u51fb\u79fb\u52a8",L"AttackMove",absent);
    Check(entry.Rank(SearchTerm(L"\u79fb\u52a8"))==1 && entry.Rank(SearchTerm(L"attackmove"))==0,"search remains functional without ICU");
    HotkeyDraft<Command> draft;
    for (auto* command : {&a,&b,&c}) {
        HotkeyDraft<Command>::Row row;
        row.command=command;
        row.name=command==&a ? L"Alpha" : command==&b ? L"Beta" : L"Charlie";
        row.category=command==&c ? L"Camera" : L"Control";
        row.key=row.saved='A';
        row.defaultKey='B';
        row.label=L"A";
        row.search.Set_Name(row.name,row.name,absent);
        row.search.Set_Key(row.label);
        draft.rows.push_back(std::move(row));
    }
    draft.Rebuild();
    auto live=draft.bindings;
    Check(draft.Filter({},L"",false,true).size()==3,"shared-key filter includes every member");
    draft.Set_Key(1,'B',L"B");
    Check(draft.changed==1 && draft.Filter({},L"",true,false).size()==1,"draft tracks modified rows");
    Check(live.Key(&b)=='A' && draft.bindings.Key(&b)=='B',"editing a draft does not change live bindings");
    Check(draft.Filter({},L"Control",false,false).size()==2 && draft.Filter({},L"",false,true).size()==2,"category and shared filters remain independent");
    Check(draft.Filter({SearchTerm(L"beta"),SearchTerm(L"B")},L"",false,false).size()==1,"multiple search terms must all match");
    draft.Set_Key(1,'A',L"A");
    Check(draft.changed==0,"restoring a saved key clears its modified marker");
    draft.Set_Key(0,0,L"Unbound");
    Check(draft.bindings.Key(&a)==0 && draft.bindings.At('A')->size()==2,"unbinding one row preserves shared peers");
    draft.Accept();
    Check(draft.changed==0 && draft.rows[0].saved==0,"apply accepts the current draft as the new cancellation baseline");
    Check(live.Key(&a)=='A',"discarded drafts never mutate the previous live snapshot");
    std::puts("PASS hotkey grouping, lifetime, precedence and search");
}
