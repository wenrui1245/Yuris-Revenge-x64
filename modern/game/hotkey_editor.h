// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "hotkey_bindings.h"
#include "hotkey_search.h"

namespace YR::Input {
// The standard three-button message box maps Escape and close to its second button.
template<class Prompt,class Save> bool Confirm_Hotkey_Exit(bool dirty,Prompt prompt,Save save) {
    if (!dirty) return true;
    switch (prompt()) {
    case 0: return save();
    case 2: return true;
    default: return false;
    }
}
template<class Command> class HotkeyDraft {
public:
    struct Row {
        const Command* command{};
        std::wstring name,category,description,id,label;
        SearchEntry search;
        int key{},saved{},defaultKey{};
    };
    struct Result { size_t row; int rank; };
    std::vector<Row> rows;
    Bindings<Command> bindings;
    size_t changed{};
    void Rebuild() {
        std::vector<typename Bindings<Command>::Entry> entries;
        entries.reserve(rows.size());
        changed=0;
        for (const auto& row : rows) {
            if (row.key) entries.push_back({row.key,row.command});
            changed+=row.key!=row.saved;
        }
        bindings.Replace(entries);
    }
    bool Set_Key(size_t index,int key,std::wstring label) {
        auto& row=rows.at(index);
        if (row.key==key) return false;
        changed-=row.key!=row.saved;
        bindings.Remove_Command(row.command);
        if (key) bindings.Add_Index(key,row.command);
        row.key=key;
        row.label=std::move(label);
        row.search.Set_Key(row.label);
        changed+=row.key!=row.saved;
        return true;
    }
    void Accept() {
        for (auto& row : rows) row.saved=row.key;
        changed=0;
    }
    std::vector<Result> Filter(const std::vector<SearchTerm>& terms,std::wstring_view category,bool changedOnly,bool sharedOnly) const {
        std::vector<Result> result;
        result.reserve(rows.size());
        for (size_t i=0;i<rows.size();++i) {
            const auto& row=rows[i];
            if (!category.empty() && row.category!=category) continue;
            if (changedOnly && row.key==row.saved) continue;
            if (sharedOnly) {
                const auto group=bindings.At(row.key);
                if (!group || group->size()<2) continue;
            }
            int rank=0;
            bool matches=true;
            for (const auto& term : terms) {
                const int part=row.search.Rank(term);
                if (part<0) { matches=false; break; }
                rank=(std::max)(rank,part);
            }
            if (matches) result.push_back({i,rank});
        }
        if (!terms.empty()) std::stable_sort(result.begin(),result.end(),[](const Result& a,const Result& b) { return a.rank<b.rank; });
        return result;
    }
};
}
