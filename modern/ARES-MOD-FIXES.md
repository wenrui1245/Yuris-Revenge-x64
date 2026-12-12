# Ares 3.0p1 模组逻辑修正核对表

依据本地说明书 `bugfixes/type2/index.html`。下表按目录顺序记录 80 页的 84 个条目。路径以 `bugfixes/type2/` 为起点，页内锚点单独列项。范围仅限该目录，其他 Ares 扩展和性能修正另见[集成计划](ARES-INTEGRATION.md)。

“实现或核对结果”记录 x64 源码行为，包含此前已有的实现。自动测试覆盖部分路径。画面、战役、多人同步和真实 MOD 存读档需要单独验收。

| 序号 | 说明书相对路径 | 实现或核对结果 | 源文件 |
| ---: | --- | --- | --- |
| 1 | `aircrafttypesandrailguns.html` | 射击途中目标被同步销毁时停止使用目标引用 | [aircraft](../src/aircraft.cpp) |
| 2 | `airtoaircombat.html` | 飞机可选择能对空的弹种攻击空中目标 | [aircraft](../src/aircraft.cpp) |
| 3 | `alternatetheaterartforbuildingtypes.html` | 新剧场图像允许任意英文字母前缀 | [objtype](../src/objtype.cpp) |
| 4 | `ambientdamage.html` | 轨道效果的 AmbientDamage 为零时跳过伤害 | [techno](../src/techno.cpp) |
| 5 | `amphibiousobjectssinkwhenchronoshiftedontowater.html` | 已有两栖单位传送到水面的判定 | [teleport](../src/teleport.cpp) |
| 6 | `animationdamagewarheads.html` | 动画优先采用显式 Warhead，未配置时保留原回退 | [anim](../src/anim.cpp) |
| 7 | `armoryexit.html` | 出口受阻等待重试，避免重复训练 | [building](../src/building.cpp) |
| 8 | `assaultermixup.html` | 突袭按实际攻击者与受害者结算 | [building](../src/building.cpp) |
| 9 | `baseunit.html` | BaseUnit 判定覆盖配置的全部条目 | [house](../src/house.cpp) |
| 10 | `buildableconstructionyards.html` | 取消建造建造厂时保护生产关联 | [building](../src/building.cpp) |
| 11 | `buildablesecretlabs.html` | 秘密实验室按可用候选分配奖励，处理无候选情况 | [building](../src/building.cpp) |
| 12 | `buildconst.html` | 低电量提示检查完整 BuildConst | [house](../src/house.cpp) |
| 13 | `buildingtypesandinfantrytypesdonotreloadammoproperly.html` | 步兵和普通建筑按计时器装填，医院与军械库例外 | [building](../src/building.cpp)、[infantry](../src/infantry.cpp) |
| 14 | `buildingtypeupgradesarenotviableprerequisites.html` | 已接入升级计数及前置条件 | [house](../src/house.cpp) |
| 15 | `buildlimitqueues.html` | 已核对在产和队列的唯一计数 | [house](../src/house.cpp) |
| 16 | `c4veteranability.html` | 执行爆破任务时承认老兵获得的 C4 能力 | [infantry](../src/infantry.cpp) |
| 17 | `carryallcargothings.html` | 吊运时只同步朝向，释放失败回挂，成功后警戒并尝试归队 | [aircraft](../src/aircraft.cpp) |
| 18 | `chronotransportdeploy.html` | 传送显形期间禁止鼠标部署 | [techno](../src/techno.cpp) |
| 19 | `cloakableaircrafttypesandbuildingtypes.html` | 飞机和建筑初始化隐形能力 | [aircraft](../src/aircraft.cpp)、[building](../src/building.cpp) |
| 20 | `cloakablespawners.html` | 临时隐形不销毁子机 | [techno](../src/techno.cpp) |
| 21 | `cloakdamage.html` | 零伤害与治疗不触发受击显形 | [techno](../src/techno.cpp) |
| 22 | `cloakwrench.html` | 隐形建筑维修时隐藏扳手 | [techno](../src/techno.cpp) |
| 23 | `custompalettes.html` | 取消单一额外色盘限制，各剧场仍需对应文件 | [techtype](../src/techtype.cpp) |
| 24 | `destroyablecliffs.html` | 普通命中也按 CollapseChance 处理可破坏悬崖 | [combat](../src/combat.cpp) |
| 25 | `destroyanimscausereconnectionerrors.html` | 摧毁动画使用同步随机源 | [unit](../src/unit.cpp)、[building](../src/building.cpp) |
| 26 | `destroyanimsdontremap.html` | 摧毁动画继承所属方和重映射 | [building](../src/building.cpp)、[unit](../src/unit.cpp) |
| 27 | `digsound.html` | 核弹可独立配置 SW.ActivationSound | [super](../src/super.cpp)、[suprtype](../src/suprtype.cpp) |
| 28 | `ejectlastpassenger.html` | 只有 Gunner 保留最后一名乘客 | [unit](../src/unit.cpp) |
| 29 | `engineertechniciancrew.html` | 工程师残兵的重复抽取有终止条件 | [building](../src/building.cpp) |
| 30 | `engineertechniciancrew.html#crash-with-undefined-engineer-technician-and-crew` | 工程师、技术员或驾驶员缺失时跳过无效类型 | [building](../src/building.cpp) |
| 31 | `factoryloadsharing.html` | 已接入同类型工厂分摊与等待出厂 | [building](../src/building.cpp) |
| 32 | `freeunit.html` | 免费单位按采矿能力分配采矿或区域警戒任务 | [building](../src/building.cpp) |
| 33 | `gapradius.html` | 干扰半径扩为整数，约束到地图范围 | [techtype](../src/techtype.cpp)、[techno](../src/techno.cpp) |
| 34 | `hardcodedwallgateinteractions.html` | 自定义 Wall 覆盖物支持己方闸门放置 | [cell](../src/cell.cpp)、[building](../src/building.cpp) |
| 35 | `hijackersarereimbursedwhenaunitisgrinded.html` | 回收被劫持单位时处理劫持者退款 | [unit](../src/unit.cpp) |
| 36 | `infantrycloaking.html` | 隐形步兵进入射程后再显形 | [infantry](../src/infantry.cpp) |
| 37 | `infantrylostinspecialfunctionbuildings.html` | 医院和军械库移除时尝试安全放出内部步兵 | [building](../src/building.cpp) |
| 38 | `initialveterancameos.html` | 国家初始老兵在加入侧边栏时选择备用图标 | [sidebar](../src/sidebar.cpp) |
| 39 | `ivanbombscanonlybefiredbyinfantrytypes.html` | 放置者不再限于步兵 | [techno](../src/techno.cpp)、[bomb](../src/bomb.cpp) |
| 40 | `ivanbombscloak.html` | 临时隐形不清除放置者关联 | [tracker](../src/tracker.cpp) |
| 41 | `jumpjetshadows.html` | 跳跃喷气 SHP 阴影根据离地高度投影 | [unit](../src/unit.cpp)、[techno](../src/techno.cpp) |
| 42 | `looseshpfilecrash.html` | 散装 SHP 使用匹配的数组释放方式 | [objtype](../src/objtype.cpp) |
| 43 | `mindcontrollerparasites.html` | 寄生控制者不绘制错误连接线 | [capturemanager](../src/capturemanager.cpp) |
| 44 | `mindcontrolslaves.html` | 所属方转移时同步已绑定奴隶 | [techno](../src/techno.cpp) |
| 45 | `miragelogicwithturretsbarrels.html` | 地形伪装不再叠绘真实炮塔和炮管 | [unit](../src/unit.cpp) |
| 46 | `missilespawnbuildings.html` | 建筑作为生成者时避免按移动单位读取 | [spawnmanager](../src/spawnmanager.cpp) |
| 47 | `movingalphalights.html` | 光照跟随物体和朝向，隐形、地形伪装和地下状态停用 | [alphashp](../src/alphashp.cpp) |
| 48 | `multipleaifactoriescloneunits.html` | AllowParallelAIQueues 控制同类工厂并行生产 | [house](../src/house.cpp)、[building](../src/building.cpp) |
| 49 | `multipleaifactoriescloneunits.html#ai-ignores-buildlimit-when-creating-teams` | AllowBypassBuildLimit 按简单、中等、困难约束组队 | [teamtype](../src/teamtype.cpp)、[house](../src/house.cpp) |
| 50 | `negativelydamagingweaponswithanimlist.html` | 负伤害选取动画时限制索引 | [combat](../src/combat.cpp) |
| 51 | `newconstructionoptions.html` | 按工厂类别和海陆计数检查选项，保留 AI 规划的所有权限制 | [sidebar](../src/sidebar.cpp)、[objtype](../src/objtype.cpp) |
| 52 | `nospawnaltturret.html` | 无子机备用模型与炮塔分开加载、缓存和释放 | [objtype](../src/objtype.cpp)、[unit](../src/unit.cpp) |
| 53 | `occupierhouses.html` | 战役同一玩家控制的不同所属方可以共同驻军 | [infantry](../src/infantry.cpp)、[building](../src/building.cpp) |
| 54 | `occupiersalwaystrained.html` | 驻军按 Trainable 判断经验 | [techno](../src/techno.cpp) |
| 55 | `opentoppedgunnersandtemporals.html` | 乘客的时空装置被载具借用时阻止无装置射击 | [techno](../src/techno.cpp) |
| 56 | `opentoppedtransportsdonotdecloaktofire.html` | 乘客开火按 DecloakToFire 让载具显形 | [techno](../src/techno.cpp) |
| 57 | `overridingmissionsmdpkt.html` | 扩展 MIX 优先于语言包读取任务列表 | [startup](../src/startup.cpp)、[init](../src/init.cpp) |
| 58 | `paradropcrash.html` | 伞降成功才清理载机关联 | [aircraft](../src/aircraft.cpp) |
| 59 | `pktduplication.html` | 独立解析各 PKT，防止条目跨文件重复 | [session](../src/session.cpp) |
| 60 | `playeratx.html` | 多人事件解析 4475 至 4482，空位和战败方不触发 | [tevent](../src/tevent.cpp) |
| 61 | `playsoundatrandomwp.html` | 随机音效使用有效路径点，处理空集合 | [taction](../src/taction.cpp) |
| 62 | `producecash.html` | 按完整延时结算现金，启动金额为零也能启动 | [building](../src/building.cpp) |
| 63 | `radbeamsandwavesusingthewrongflh.html` | 射线与波使用实际开火槽的发射坐标 | [techno](../src/techno.cpp)、[wave](../src/wave.cpp) |
| 64 | `radiationcolorsandsnow.html` | 雪地保留配置的辐射色 | [radsite](../src/radsite.cpp) |
| 65 | `reinforcementsandmultiplayermaptriggers.html` | 不存在或已战败的增援方不创建小队 | [reinf](../src/reinf.cpp) |
| 66 | `remappablewalls.html` | 按围墙实际所属方绘制重映射 | [cell](../src/cell.cpp) |
| 67 | `shpcompression1.html` | 压缩图像的行缓冲覆盖 16 位图像宽度 | [blit](../src/blit.cpp) |
| 68 | `sonicwall.html` | 声波按 Wall 决定是否破坏墙体 | [wave](../src/wave.cpp) |
| 69 | `sonicwaveambientdamage.html` | 声波的范围伤害和弹头取自发射时的配置 | [wave](../src/wave.cpp) |
| 70 | `specialweaponsnowfunctioninsecondaryslots.html` | 主副槽均初始化特殊能力 | [techno](../src/techno.cpp) |
| 71 | `spyplanecountdecoupledfromallyparadropnum.html` | SpyPlane.Count 独立于盟军伞兵数量 | [super](../src/super.cpp)、[suprtype](../src/suprtype.cpp) |
| 72 | `subterraneanleavingmap.html` | 空目标不再引导地下单位驶向地图原点 | [tunnel](../src/tunnel.cpp) |
| 73 | `summonedairstrikesnolongerdependentonsovparadropinf.html` | 召唤空袭不依赖苏军伞兵表 | [airstrike](../src/airstrike.cpp) |
| 74 | `temporalwarheadsstillaffectobjectsthatarenotwarpable.html` | 原有不可超时空抹除判定在产生副作用前返回 | [temporal](../src/temporal.cpp) |
| 75 | `the100unitbug.html` | 三类 AI 需求缓冲按类型数量分配并复用 | [house](../src/house.cpp) |
| 76 | `toolongidnames.html` | 实例化超过 24 字符的类型 ID 时告警 | [abstype](../src/abstype.cpp) |
| 77 | `unitinstancesnotcountingtowardsbuildlimit.html` | 已核对机场、部署形态和劫持者的数量上限 | [house](../src/house.cpp) |
| 78 | `unitsoundsplayedatinappropriatetimes.html` | 被运输步兵不播放进出水声 | [infantry](../src/infantry.cpp) |
| 79 | `unitsoverpoweringbuildings.html` | 车辆可参与建筑充能 | [building](../src/building.cpp)、[techno](../src/techno.cpp) |
| 80 | `vehicleparadropoffset.html` | 车辆伞降使用格中心 | [aircraft](../src/aircraft.cpp) |
| 81 | `waves.html` | 磁力波对离开射程的目标断开 | [wave](../src/wave.cpp) |
| 82 | `waves.html#issonic-waves-and-hardcoded-ranges` | 声波寿命使用实际射程 | [wave](../src/wave.cpp) |
| 83 | `waves.html#islaser-and-isbiglaser-on-lower-detail-levels` | 低细节模式仍绘制激光波 | [wave](../src/wave.cpp) |
| 84 | `whiteboybug.html` | 各页签动态扩容，存档按实际条目恢复生产引用 | [sidebar](../src/sidebar.cpp)、[mouse](../src/mouse.cpp) |

## 性能与生命周期

- 同类 AI 工厂按厂别与海陆属性直接查五个槽。放弃、完成、移除和读档恢复维护对应关联。主副武器只在创建时检查两个槽。奴隶转移仅在易主时处理管理器关联的节点，每名成员必须各自变更所属方。
- AI 需求复用三类类型缓冲，决策时仅初始化对应类型的区间。原算法需要比较候选需求，固定 100 项会越界。低电量和基地存续判断按配置列表提前退出，最坏读取整个列表中每种类型的既有数量，避免遍历地图物体。秘密实验室分配时对候选做一次等概率抽取，无需另存并维护整份可用候选。
- 每个侧边栏条目加入时只查对应国家的同类老兵列表一次。列表无反向索引，额外维护全国家索引会增加读档和跨局失效成本。复用原有插入排序，绘制只读已记录的标记。页签清空后复用容量，存档仅写实际条目，读档按条目恢复工厂引用。单页超过 1048576 条的存档视为异常。
- 放出滞留步兵只处理建筑自身乘员。出口堵塞时保留等待状态。建筑移除后如果连安全落点和正常出口都不可用，删除无法放置的乘员，避免留下指向已移除建筑的关联。
- 移动光照复用已有每逻辑帧的光源更新，范围为已创建的光源。读取位置、朝向、隐形与地下状态后只标记变化的矩形。每个方向仅支持未压缩帧。干扰半径按地图边界约束，仍需逐格更新范围内的遮蔽计数，大范围会增加耗时。
- 扩展包沿用启动阶段 99 至 00 的固定探测，只改变优先级。地图预览只在初始化或选项变化时解码。直接读取列表项数据，按实际图像尺寸解码每个像素。拒绝任一边超过 4096 或 PreviewPack 超过 524288 条的预览。无有效图像时清空预览区域。

## 回归记录与人工验收

使用 VS 2026 v145、x64、RelWithDebInfo。运行 CTest 和 `tools/test-native-ares.ps1 -SkipBuild`。生产专项覆盖 96 项侧边栏、重复加入、工厂缺失、初始老兵、清空和两张不同尺寸与颜色的预览连续读取，另测预览缺失及超大尺寸。该测试直接调用编译后的游戏入口，未驱动菜单窗口。

1. 在遭遇战地图列表用鼠标和方向键交替选择两张不同地图，切换模式后取消，再确认选择。检查右上角图像、出生点、房间实际地图和无图时的清空效果。
2. 新开局加入超过 75 项的页签，滚动、排队、取消、存盘并重载。核对工厂关联、老兵标志和已有队列。
3. 检查移动光照的隐显和朝向、起降阴影、伪装、备用模型及低细节波效果。测试堵塞出口、移除建筑和运输失败时乘员去向。
4. 用同一随机种子在双客户端比较秘密实验室奖励、摧毁动画、并行工厂和无效玩家增援的逐帧同步结果。
