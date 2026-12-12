// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
static void AttachmentChecks(HouseClass &owner)
{
    VehicleOrder type("AE_HOST");
    WarheadTypeClass wh("AE_TEST");
    CCINIClass ini;
    ini.Put_Int(wh.Name(), "AttachEffect.Duration", 2);
    ini.Put_String(wh.Name(), "AttachEffect.FirepowerMultiplier", "150%");
    ini.Put_String(wh.Name(), "AttachEffect.ROFMultiplier", "50%");
    ini.Put_String(wh.Name(), "AttachEffect.Cloakable", "yes");
    ini.Put_String(wh.Name(), "AttachEffect.DiscardOnEntry", "yes");
    Check(wh.Read_INI(ini) && wh.Effect.Duration == 2, "attached effect duration read");
    Product unit(type, owner, RTTI_UNIT);
    unit.IsActive = true;
    unit.Strength = 50;
    unit.IsInLimbo = false;
    auto &fx = unit.Effects;
    fx.Apply(unit, wh);
    fx.Tick(unit);
    fx.Apply(unit, wh);
    fx.Tick(unit);
    Check(fx.Firepower == 1.5 && fx.ROF == 0.5 && fx.Cloak, "reapplication refreshes without stacking");
    fx.Tick(unit);
    Check(!fx.Head && fx.Firepower == 1 && fx.ROF == 1 && !fx.Cloak, "expiration clears derived modifiers");
    wh.Effect.Cumulative = true;
    fx.Apply(unit, wh);
    fx.Apply(unit, wh);
    Check(fx.Firepower == 2.25 && fx.ROF == 0.25, "cumulative independent multipliers");
    IStream *stream = nullptr;
    if (SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream))) {
        LARGE_INTEGER start{};
        auto copy = fx;
        Check(SUCCEEDED(fx.Save(stream)) && SUCCEEDED(stream->Seek(start, STREAM_SEEK_SET, nullptr)) &&
            SUCCEEDED(copy.Load(stream)) && copy.Head && copy.Head != fx.Head &&
            SUCCEEDED(Swizzler.Here_I_Am(reinterpret_cast<SwizzleID>(&wh), &wh)) &&
            SUCCEEDED(Swizzler.Reset()), "restored effects own separate nodes and resolve source identities");
        Swizzler.Discard();
        copy.Expired(&wh);
        Check(!copy.Head && copy.Firepower == 1 && fx.Firepower == 2.25, "detaching a restored source only invalidates its host");
        copy.Clear();
        ULARGE_INTEGER length{};
        LARGE_INTEGER end{};
        end.QuadPart = -1;
        Check(SUCCEEDED(stream->Seek(end, STREAM_SEEK_END, &length)) &&
            SUCCEEDED(stream->SetSize(length)) && SUCCEEDED(stream->Seek(start, STREAM_SEEK_SET, nullptr)) &&
            FAILED(copy.Load(stream)) && !copy.Head && copy.Firepower == 1 && SUCCEEDED(Swizzler.Reset()),
            "truncated effect chain leaves neither partial nodes nor pending swizzles");
        stream->Release();
    } else Check(false, "allocate effect stream");
    fx.Hide(true);
    Check(!fx.Head && !fx.Cloak, "discard on entry drops all stacks");
    type.Effect.Duration = 1;
    type.Effect.InitialDelay = 1;
    type.Effect.Delay = 2;
    type.Effect.Armor = 2;
    fx.Tick(unit);
    Check(fx.Armor == 1, "intrinsic effect waits on first activation");
    fx.Tick(unit);
    Check(fx.Armor == 2, "intrinsic effect takes effect after initial delay");
    fx.Tick(unit);
    fx.Tick(unit);
    Check(fx.Armor == 1, "intrinsic effect waits between cycles");
    fx.Tick(unit);
    Check(fx.Armor == 2, "intrinsic effect restarts");
    fx.Clear();

    TEventClass event;
    CDTimerClass<FrameTimerClass> timer(0);
    bool tripped = false;
    event.Event = TEventType(62);
    unit.EMPLockRemaining = 10;
    Check(event(event.Event, &owner, &unit, timer, tripped, nullptr) &&
        !event(TEventType(64), &owner, &unit, timer, tripped, nullptr), "EMP onset ignores a different event");
    unit.EMPLockRemaining = 0;
    Check(!event(event.Event, &owner, &unit, timer, tripped, nullptr), "EMP onset cannot fire after recovery");
    event.Event = TEventType(64);
    Check(event(event.Event, &owner, &unit, timer, tripped, nullptr), "EMP recovery requires unlocked target");
    unit.IsInLimbo = true;

    ini.Put_String("MouseCursors", "TestCursor", "3,2,4,7,2,Center,Bottom");
    ini.Put_String("TEST", "Cursor.Attack", "TestCursor");
    AresCursor cursor{};
    cursor.ReadKey(ini, "TEST", "Cursor.Attack");
    Check(cursor.Fits(9, true) && !cursor.Fits(8, true) && cursor.X == 12345 &&
        cursor.Y == 54321 && !cursor.Fits(4, false), "cursor checks both sprite ranges and hotspot");
    Check(AresIvan::Icon(13, true, 0, 0, 1) == 12 && AresIvan::Icon(13, false, 12, 0, 12) == 11 &&
        AresIvan::Icon(4, false, 4, 1, 3) == 3 && !AresIvan::Icon(1, false, 0, 1, 1),
        "short timers and odd frame sets never overrun the indicator");
    WeaponTypeClass tool("TEST");
    ini.Put_String("TEST", "IvanBomb.DeathBomb", "yes");
    ini.Put_String("TEST", "IvanBomb.Detachable", "no");
    ini.Put_String("TEST", "IvanBomb.DetonateOnSell", "no");
    ini.Put_String("TEST", "IvanBomb.CanDetonateDeathBomb", "yes");
    tool.Ivan.Read(ini, "TEST");
    BombClass indicator;
    indicator.OwnerHouse = &owner;
    indicator.SourceWeapon = &tool;
    indicator.DeathBomb = tool.Ivan.Death;
    Check(indicator.Manual() && !indicator.Detachable() && !tool.Ivan.AlliedDeath,
        "weapon options keep allied mode and manual control independent");
    indicator.Sell();
    Check(indicator.Harmless && !indicator.Manual(), "sale disarms a non-triggering indicator");
}
