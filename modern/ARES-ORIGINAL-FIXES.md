# Ares 原版修复逐项核对

范围采用 Ares 3.0 文档的原版修复目录，共 54 项。状态为“已实现”表示原生入口已修改并通过专项对照，完整游戏场景仍需实机验收。“待核对”项继续检查当前引擎与参考行为。

| 项目 | 状态 | 原生入口或核对记录 |
| --- | --- | --- |
| [Aircraft Can Be Manually Docked to Structures](https://ares-developers.github.io/Ares-docs/bugfixes/type1/aircraftdock.html) | 已实现 | AircraftClass::What_Action |
| [AI Targeting Cloaked Objects With Major Super Weapons](https://ares-developers.github.io/Ares-docs/bugfixes/type1/aitargetingcloakedobjectswithmajorsuperweapons.html) | 待核对 |  |
| [Animated Cursors](https://ares-developers.github.io/Ares-docs/bugfixes/type1/animatedcursors.html) | 待核对 |  |
| [Bouncing Animation Damage Issues](https://ares-developers.github.io/Ares-docs/bugfixes/type1/animdamage.html) | 待核对 |  |
| [Infantry Cannot Enter Battle Bunkers in Red Health](https://ares-developers.github.io/Ares-docs/bugfixes/type1/battlebunkerredhealth.html) | 已实现 | BuildingClass::CanBeOccupiedBy |
| [Behind Anim and OpenTopped Transports](https://ares-developers.github.io/Ares-docs/bugfixes/type1/behindanimopentopped.html) | 待核对 |  |
| [Blocking Enemy Refineries and War Factories](https://ares-developers.github.io/Ares-docs/bugfixes/type1/blockedrefinerywarfactory.html) | 待核对 |  |
| [Burst Abuse](https://ares-developers.github.io/Ares-docs/bugfixes/type1/burstabuse.html) | 已实现 | TechnoClass::Assign_Target |
| [Chaos Gas (Psychedelic=yes) and the Stop Command](https://ares-developers.github.io/Ares-docs/bugfixes/type1/chaosgasandstopcommand.html) | 已实现 | FUN_00730EA0 |
| [Checksummer Implementation Error](https://ares-developers.github.io/Ares-docs/bugfixes/type1/checksumimpl.html) | 待核对 |  |
| [Aborting the Chronoshift announces the Chronosphere as ready](https://ares-developers.github.io/Ares-docs/bugfixes/type1/chronoshiftabort.html) | 待核对 |  |
| [Chronoshift Will Sink Jumpjet Units](https://ares-developers.github.io/Ares-docs/bugfixes/type1/chronoshiftwillsinkjumpjetunits.html) | 待核对 |  |
| [Construction Yard Capture Crash](https://ares-developers.github.io/Ares-docs/bugfixes/type1/conyardcapture.html) | 待核对 |  |
| [Distance Calculation Causes Overflow](https://ares-developers.github.io/Ares-docs/bugfixes/type1/distanceoverflow.html) | 已实现 | ObjectClass::Relative_Distance |
| [Enemy Harvester Guard Mode Exploit](https://ares-developers.github.io/Ares-docs/bugfixes/type1/enemyharvesterguardmodeexploit.html) | 已实现 | FUN_00730D60 |
| [Firing Voices and Veterancy](https://ares-developers.github.io/Ares-docs/bugfixes/type1/firingvoicesandveterancy.html) | 待核对 |  |
| [Force Shield and AI Exploit](https://ares-developers.github.io/Ares-docs/bugfixes/type1/forceshieldexploit.html) | 待核对 |  |
| [Frozen Mutation (MakeInfantry) Animations](https://ares-developers.github.io/Ares-docs/bugfixes/type1/frozenmutationmakeinfantryanimations.html) | 待核对 |  |
| [Units in Guard Mission Will not Chase Aircraft](https://ares-developers.github.io/Ares-docs/bugfixes/type1/guardapproachtarget.html) | 待核对 |  |
| [Infantry Deploy Glitch](https://ares-developers.github.io/Ares-docs/bugfixes/type1/infantrydeploy.html) | 待核对 |  |
| [Disappearing Ivan Bombs](https://ares-developers.github.io/Ares-docs/bugfixes/type1/ivanbombsdisappearing.html) | 待核对 |  |
| [Crazy Ivans Cannot Enter Grinders](https://ares-developers.github.io/Ares-docs/bugfixes/type1/ivanentergrinder.html) | 待核对 |  |
| [Last Target not Cleared Correctly](https://ares-developers.github.io/Ares-docs/bugfixes/type1/lasttargetbug.html) | 已实现 | TechnoClass::Detach |
| [Load Screen Colors](https://ares-developers.github.io/Ares-docs/bugfixes/type1/loadscreencolors.html) | 待核对 |  |
| [Mind-Controlled Buildings Stopped Working When Freed](https://ares-developers.github.io/Ares-docs/bugfixes/type1/mindcontrolbuildings.html) | 待核对 |  |
| [Misleading Veteran Naval Cameos](https://ares-developers.github.io/Ares-docs/bugfixes/type1/misleadingveterannavalcameos.html) | 待核对 |  |
| [MultiplayPassive=yes Houses Anger Players](https://ares-developers.github.io/Ares-docs/bugfixes/type1/multiplaypassiveanger.html) | 已实现 | HouseClass::Add_Anger |
| [NoSpawnAlt and Temporal Warheads](https://ares-developers.github.io/Ares-docs/bugfixes/type1/nospawnalttemporal.html) | 待核对 |  |
| [Occupiers Are Promoted Only After Exiting Building](https://ares-developers.github.io/Ares-docs/bugfixes/type1/occupierpromotion.html) | 待核对 |  |
| [Open-Topped Vehicles and Defensive Structures Exploit](https://ares-developers.github.io/Ares-docs/bugfixes/type1/opentoppedjambuildings.html) | 待核对 |  |
| [Parasites Gaining Experience From Killing Allies](https://ares-developers.github.io/Ares-docs/bugfixes/type1/parasitesexperience.html) | 已实现 | ParasiteClass::UpdateSquid |
| [Parasites In Airborne Units](https://ares-developers.github.io/Ares-docs/bugfixes/type1/parasitesinairborneunits.html) | 已实现 | ParasiteClass::Detach |
| [Pip Distortion Bug](https://ares-developers.github.io/Ares-docs/bugfixes/type1/pipdistortionbug.html) | 待核对 |  |
| [Prism Support Bugs](https://ares-developers.github.io/Ares-docs/bugfixes/type1/prismsupportbugs.html) | 待核对 |  |
| [Minimizing While Radial Indicator Visible](https://ares-developers.github.io/Ares-docs/bugfixes/type1/radialindicatorcrash.html) | 待核对 |  |
| [Crates Disappear When Loading A Game](https://ares-developers.github.io/Ares-docs/bugfixes/type1/savegamecrates.html) | 待核对 |  |
| [Secret Lab Boon Weighting](https://ares-developers.github.io/Ares-docs/bugfixes/type1/secretlabboonweighting.html) | 待核对 |  |
| [Selling Buildings Exploits](https://ares-developers.github.io/Ares-docs/bugfixes/type1/sellingbuildingsexploits.html) | 待核对 |  |
| [Units Being Repaired on Shipyards are Immune to Damage](https://ares-developers.github.io/Ares-docs/bugfixes/type1/shipyardrepairimmune.html) | 已实现 | UnitClass::Take_Damage |
| [Robot Tank Sounds On Loading Screen](https://ares-developers.github.io/Ares-docs/bugfixes/type1/soundsplayingwhenloading.html) | 待核对 |  |
| [Spying on Allied Buildings](https://ares-developers.github.io/Ares-docs/bugfixes/type1/spyingalliedbuildings.html) | 待核对 |  |
| [Super Weapon Option Affected Campaigns](https://ares-developers.github.io/Ares-docs/bugfixes/type1/superweaponoption.html) | 已实现 | HouseClass 超武检查 |
| [Tech Structures and Animations](https://ares-developers.github.io/Ares-docs/bugfixes/type1/techstructuresneedsengineer.html) | 待核对 |  |
| [Temporal Warheads and Potential Occupation Targets](https://ares-developers.github.io/Ares-docs/bugfixes/type1/temporalwarheadsandpotentialoccupationtargets.html) | 待核对 |  |
| [Temporal Warheads Earn Experience By Killing Friendly Units](https://ares-developers.github.io/Ares-docs/bugfixes/type1/temporalwarheadsearnexperiencebykillingfriendlyunits.html) | 已实现 | TemporalClass::AI |
| [Temporal Warheads Gain Double Experience](https://ares-developers.github.io/Ares-docs/bugfixes/type1/temporalwarheadsgaindoubleexperience.html) | 已实现 | TemporalClass::AI |
| [Repair Wrench Playing When Warping Out](https://ares-developers.github.io/Ares-docs/bugfixes/type1/temporalwrench.html) | 待核对 |  |
| [Out of Bounds Array Access Could Lead to Crashes](https://ares-developers.github.io/Ares-docs/bugfixes/type1/threatposedestimatescrash.html) | 待核对 |  |
| [Too Many Secret Labs](https://ares-developers.github.io/Ares-docs/bugfixes/type1/toomanysecretlabs.html) | 待核对 |  |
| [Selling Unit on Dock Structures](https://ares-developers.github.io/Ares-docs/bugfixes/type1/unitselldock.html) | 待核对 |  |
| [Unit Sounds Played At Inappropriate Times](https://ares-developers.github.io/Ares-docs/bugfixes/type1/unitsoundsplayedatinappropriatetimes.html) | 待核对 |  |
| [Visual Effects Switched Off Erratically](https://ares-developers.github.io/Ares-docs/bugfixes/type1/visualeffectsdisabled.html) | 待核对 |  |
| [Voxel Animation Damage Issues](https://ares-developers.github.io/Ares-docs/bugfixes/type1/voxelanimdamage.html) | 待核对 |  |
| [Warhead Verses‘ Special Values](https://ares-developers.github.io/Ares-docs/bugfixes/type1/warheadversesspecialvalues.html) | 待核对 |  |

## 寄生修复的专项范围

乌贼处决经验覆盖敌方、本方、盟友及不可训练单位。寄生坐标跟随覆盖仍在 Limbo 的体内状态和已经离开宿主的活动状态。空中宿主清理覆盖宿主坐标和坠落标记、低空及海军类型的原有出口、放置失败后的清理和初始化计数恢复。空中放置成功场景的专项在原生 Unlimbo 入口截取参数，坠落过程及落地伤害由实机验收覆盖。
