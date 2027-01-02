// SPDX-License-Identifier: GPL-3.0-or-later
// Included inside GameExtensions::Battle, after native operations.
namespace {
int StancePolicy(const TechnoClass& t,int kind) noexcept {
    auto e=Native(YR_B_STANCE,0,t.House,&t);e.kind=kind;
    e.type_index=t.TClass->Fetch_Heap_ID();return Reduce(e,0,3);
}
bool StanceEligible(const TechnoClass& t,int mode,bool contained=false) noexcept {
    if ((mode!=1 && mode!=2) || !t.TClass || !t.House || !t.IsActive || (t.IsInLimbo && !contained) ||
        t.Strength<=0 || t.DestructionSettled || t.Berzerk) return false;
    const int policy=StancePolicy(t,mode==1 ? 4:5);
    if (!policy) return false;
    if (policy==2) return true; // explicit Togglable=yes
    const auto* type=t.TClass;
    const bool armed=t.Get_Class_Weapon_Data(0) && t.Get_Class_Weapon_Data(0)->Weapon;
    if (!armed && !type->OpenTopped) return false;
    if (t.Fetch_RTTI()==RTTI_INFANTRY) {
        const auto* inf=static_cast<const InfantryClass&>(t).Class;
        if (inf->IsEngineer || inf->IsAgent) return false;
    }
    return t.Fetch_RTTI()!=RTTI_BUILDING || !static_cast<const BuildingClass&>(t).Class->IsEMPulseCannon;
}
int StanceBits(const TechnoClass& t) noexcept {
    const int defaults=StancePolicy(t,6);
    return (defaults&~t.StanceOverride)|(t.StanceActive&t.StanceOverride);
}
int32_t __cdecl StanceSelection(int32_t mode) noexcept {
    if (!PlayerPtr || !Scen || Session.MultiplayerObserver || Scen->IsInputLocked) return -1;
    bool any=false,all=true;
    // One key-down only; selection is the authoritative bounded input set.
    // No frame query scans the world or maintains a second selection index.
    for (int i=0;i<CurrentObject.Count();++i) {
        const auto* o=CurrentObject[i];
        if (!o || !o->Is_Techno()) continue;
        const auto& t=*static_cast<const TechnoClass*>(o);
        if (t.House==PlayerPtr && StanceEligible(t,mode)) {any=true;all&=(StanceBits(t)&mode)!=0;}
    }
    return any ? int(!all):-1;
}
int EffectiveStances(const TechnoClass& actor) noexcept {
    const TechnoClass* subject=&actor;
    // Resolve only this object's current containment/attachment chain.
    for (int depth=0;depth<32;++depth) {
        const auto* parent=subject->Transporter ? subject->Transporter : Units::Parts::Parent(*subject);
        if (!parent) return StanceBits(*subject);
        if (parent==subject || !parent->IsActive || parent->DestructionSettled || parent->Strength<=0) return 0;
        subject=parent;
    }
    return 0;
}
bool StanceControlled(const HouseClass* owner,int sender) noexcept {
    return owner && !owner->IsDefeated && (owner->Fetch_ID()==sender ||
        (Session.Type==GAME_NORMAL && owner->Is_Player_Control()));
}
bool StanceRoot(const TechnoClass& t,int sender) noexcept {
    return StanceControlled(t.House,sender) && t.IsActive && !t.IsInLimbo && t.Strength>0 &&
        !t.DestructionSettled && !t.Berzerk;
}
void StanceVoice(TechnoClass& t,int mode,bool on) noexcept {
    if (!t.House->Is_Player_Control()) return;
    const auto* rule=RuleViews::Type(t.TClass);
    int voice=-1;
    if (rule) voice=mode==1 ? (on ? rule->voice_enter_aggressive:rule->voice_exit_aggressive)
                            : (on ? rule->voice_enter_cease:rule->voice_exit_cease);
    if (voice<0 && (mode==2 || on)) {
        const auto& preferred=mode==2 && on ? t.TClass->VoiceSelect:t.TClass->VoiceAttack;
        const auto& voices=preferred.Count() ? preferred:t.TClass->VoiceMove;
        if (voices.Count()) voice=voices.Pick(NonCriticalRandomNumber());
    }
    if (voice>=0) t.QueueVoice(voice);
}
int ChangeStance(TechnoClass& t,int mode,int desired,bool contained) noexcept {
    if (!StanceEligible(t,mode,contained)) return YR_SIM_REJECTED;
    const int previous=StanceBits(t), other=3-mode;
    const bool displace=desired && (previous&other) && StanceEligible(t,other,contained);
    t.StanceOverride|=mode;
    if (desired) t.StanceActive|=mode;
    else t.StanceActive&=~mode;
    if (displace) {t.StanceOverride|=other;t.StanceActive&=~other;}
    if (bool(previous&mode)!=bool(desired)) StanceVoice(t,mode,desired!=0);
    if (displace) StanceVoice(t,other,false);
    const bool exitAttack=mode==1 ? !desired:displace;
    if (exitAttack || (mode==2 && desired)) {
        t.Assign_Target(nullptr);
        if (exitAttack) t.QueueMission(MISSION_GUARD,false);
    }
    if (!t.IsInLimbo) t.Mark(MARK_CHANGE);
    return YR_SIM_SAMPLED;
}
int32_t __cdecl ApplyStance(uint64_t token,const YR_TechnoRefV1* ref,int32_t owner,int32_t mode,int32_t desired) noexcept {
    if (!SimulationBridge::Authorized(token)) return YR_SIM_DENIED;
    if (!ref || (mode!=1 && mode!=2) || unsigned(desired)>1) return YR_SIM_BAD_ARGUMENT;
    auto* t=Live(ref);
    if (!t || !t->House || t->House->Fetch_ID()!=owner) return YR_SIM_REJECTED;
    return ChangeStance(*t,mode,desired,false);
}
TechnoClass* StanceActor(int id,int owner) noexcept {
    auto* node=id>0 ? TargetTracker.Find_Index(id):nullptr;
    auto* obj=node ? node->Data:nullptr;
    if (!obj || !node->Registration || !obj->Is_Techno() || obj->Fetch_ID()!=id) return nullptr;
    auto* t=static_cast<TechnoClass*>(obj);
    return t->House && t->House->Fetch_ID()==owner ? t:nullptr;
}
// seat -1 is the selected object, -2 a direct passenger, >=0 an occupier.
// Verify both identities and containment on dispatch. A newly boarded unit
// cannot receive its predecessor's queued order.
bool StanceMember(const TechnoClass& root,const TechnoClass& t,int seat) noexcept {
    if (seat==-1) return &root==&t;
    if (&root==&t) return false;
    if (seat==-2) return t.Transporter==&root && t.Is_Foot();
    if (seat<0 || root.Fetch_RTTI()!=RTTI_BUILDING) return false;
    const auto& occupants=static_cast<const BuildingClass&>(root).Occupants;
    return seat<occupants.Count() && occupants[seat]==&t;
}
int32_t __cdecl ApplyMember(uint64_t token,int sender,int mode,const YR_StanceOrderV1* order) noexcept {
    if (!SimulationBridge::Authorized(token)) return YR_SIM_DENIED;
    if (!order || (mode!=1 && mode!=2) || unsigned(order->desired)>1 || sender<=0) return YR_SIM_BAD_ARGUMENT;
    auto* root=StanceActor(order->root,order->root_owner);
    auto* member=StanceActor(order->member,order->member_owner);
    if (!root || !member || !StanceRoot(*root,sender) || !StanceControlled(member->House,sender) ||
        !StanceMember(*root,*member,order->seat)) return YR_SIM_REJECTED;
    return ChangeStance(*member,mode,order->desired,order->seat!=-1);
}
}
std::wstring StanceText(int mode,bool on,int count,int displaced) {
    const auto* key=mode==1 ? (!on ? "MSG:AGGRESSIVE_STANCE_OFF" :
        displaced ? "MSG:AGGRESSIVE_STANCE_ON_V2":"MSG:AGGRESSIVE_STANCE_ON") :
        (!on ? "MSG:CEASEFIRE_STANCE_OFF":displaced ? "MSG:CEASEFIRE_STANCE_ON_V2":"MSG:CEASEFIRE_STANCE_ON");
    const auto* english=mode==1 ? (!on ? L"%i unit(s) ceased Aggressive Stance." :
        displaced ? L"%i unit(s) entered Aggressive Stance, %i unit(s) ceased Cease Fire Stance." :
        L"%i unit(s) entered Aggressive Stance.") :
        (!on ? L"%i unit(s) ceased Cease Fire Stance." :
        displaced ? L"%i unit(s) entered Cease Fire Stance, %i unit(s) ceased Aggressive Stance." :
        L"%i unit(s) entered Cease Fire Stance.");
    const auto* chinese=mode==1 ? (!on ? L"%i \u540d\u5355\u4f4d\u9000\u51fa\u4fb5\u7565\u6a21\u5f0f" :
        displaced ? L"%i \u540d\u5355\u4f4d\u8fdb\u5165\u4fb5\u7565\u6a21\u5f0f\uff0c\u5176\u4e2d %i \u540d\u9000\u51fa\u505c\u706b\u6a21\u5f0f" : L"%i \u540d\u5355\u4f4d\u8fdb\u5165\u4fb5\u7565\u6a21\u5f0f") :
        (!on ? L"%i \u540d\u5355\u4f4d\u9000\u51fa\u505c\u706b\u6a21\u5f0f" :
        displaced ? L"%i \u540d\u5355\u4f4d\u8fdb\u5165\u505c\u706b\u6a21\u5f0f\uff0c\u5176\u4e2d %i \u540d\u9000\u51fa\u4fb5\u7565\u6a21\u5f0f" : L"%i \u540d\u5355\u4f4d\u8fdb\u5165\u505c\u706b\u6a21\u5f0f");
    std::wstring text=AresCSF::CommandText(key,english,chinese);
    // Mod text may have zero, one or two counters. Never use it as a printf format.
    size_t pos=0;
    for (int value:{count,displaced}) {
        const auto index=(std::min)(text.find(L"%i",pos),text.find(L"%d",pos));
        if (index==text.npos) break;
        const auto number=std::to_wstring(value);
        text.replace(index,2,number);pos=index+number.size();
    }
    return text;
}
namespace {
int32_t __cdecl PostStance(uint32_t event,int mode,int single) noexcept try {
    if ((mode!=1 && mode!=2) || unsigned(single)>1) return YR_SIM_BAD_ARGUMENT;
    if (!PlayerPtr || !Scen || Session.MultiplayerObserver || Scen->IsInputLocked ||
        (single && CurrentObject.Count()!=1)) return YR_SIM_DENIED;
    const int sender=PlayerPtr->Fetch_ID();
    std::vector<YR_StanceOrderV1> orders;
    bool all=true;
    int displaced=0;
    // Once per key press. Group direction needs every eligible direct member.
    // Retain only needed IDs until submission, never a per-tick world index.
    for (int i=0;i<CurrentObject.Count();++i) {
        auto* object=CurrentObject[i];
        if (!object || !object->Is_Techno()) continue;
        auto& root=*static_cast<TechnoClass*>(object);
        if (!StanceRoot(root,sender)) continue;
        auto add=[&](TechnoClass* t,int seat) {
            if (!t || !StanceControlled(t->House,sender) || !StanceMember(root,*t,seat) ||
                !StanceEligible(*t,mode,seat!=-1)) return;
            const int bits=EffectiveStances(*t);
            if (bits&mode) {if (!all) return;}
            else {
                if (all) {all=false;orders.clear();}
                if ((bits&(3-mode)) && StanceEligible(*t,3-mode,seat!=-1)) ++displaced;
            }
            orders.push_back({root.Fetch_ID(),root.House->Fetch_ID(),t->Fetch_ID(),t->House->Fetch_ID(),seat,int(!all)});
        };
        add(&root,-1);
        if (single) continue;
        int left=root.Cargo.How_Many();
        for (auto* rider=root.Cargo.Attached_Object();rider && left-- > 0;
             rider=rider->Next && (rider->Next->AbstractFlags&4) ? static_cast<FootClass*>(rider->Next):nullptr)
            add(rider,-2);
        if (root.Fetch_RTTI()==RTTI_BUILDING) {
            auto& list=static_cast<BuildingClass&>(root).Occupants;
            for (int j=0;j<list.Count();++j) add(list[j],j);
        }
    }
    if (orders.empty()) return 0;
    const int sent=Modules::PostStances(event,orders.data(),int(orders.size()));
    if (sent>0 && !single && ScenarioActive) {
        const auto text=StanceText(mode,!all,sent,displaced);
        Session.Messages.Add_Message(nullptr,0,text.c_str(),PlayerPtr->Scheme,TextPrintType(0x4046),0xe1,false);
    }
    return sent;
} catch (...) {return YR_SIM_QUEUE_FULL;}
int32_t __cdecl InspectStance(const YR_TechnoRefV1* ref) noexcept {
    const auto* t=Live(ref);return t ? StanceBits(*t):-1;
}
int32_t __cdecl ReadStance(const YR_TechnoRefV1* ref) noexcept {
    const auto* t=Live(ref);return t ? ((t->StanceOverride&3)<<2)|(t->StanceActive&3):-1;
}
}
int AggressiveButton(const TechnoClass& actor) noexcept {
    if (!PlayerPtr || Session.MultiplayerObserver || !StanceRoot(actor,PlayerPtr->Fetch_ID()) ||
        !StanceEligible(actor,1)) return 1;
    return EffectiveStances(actor)&1 ? 2:3;
}
bool AggressiveStance(const TechnoClass& actor) noexcept {return (EffectiveStances(actor)&1)!=0;}
const YR_StanceV1* StanceService() noexcept {
    static const YR_StanceCommandsV1 service{{sizeof(service),1,StanceSelection,ApplyStance,ReadStance},
        PostStance,ApplyMember,InspectStance};
    return &service.base;
}
