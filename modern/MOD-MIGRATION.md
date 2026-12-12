# 尤里的复仇64位重建版 MOD 迁移指南

本文记录影响 MOD 配置和玩法的变化。每次升级请核对自己使用的标签。开发进度见 [Ares 原生集成计划](ARES-INTEGRATION.md)。

## AI 难度顺序

所有按 AI 难度填写的标签固定按**简单、中等、困难**排列。引擎不猜测旧顺序。迁移原版倒序列表时，交换第一项与第三项，同时检查规则和地图覆盖。例如原来表示“困难 30，中等 20，简单 10”的 `TotalAITeamCap=30,20,10` 改写为 `TotalAITeamCap=10,20,30`。

以下 32 个旧标签改按正序解释。整数列表少于三项时，缺少的后续难度沿用最后一项。空列表读取为零。

- `[General]` 编队和经济相关的 `TeamDelays`、`AIHateDelays`、`FillEarliestTeamProbability`、`MinimumAIDefensiveTeams`、`MaximumAIDefensiveTeams`、`TotalAITeamCap`、`MultiplayerAICM`、`AIVirtualPurifiers`、`AISlaveMinerNumber`、`HarvestersPerRefinery`、`AIExtraRefineries`。
- `[General]` 防御和单位相关的 `AlliedBaseDefenseCounts`、`SovietBaseDefenseCounts`、`ThirdBaseDefenseCounts`、`AIPickWallDefensePercent`、`DisabledDisguiseDetectionPercent`、`AIAutoDeployFrameDelay`、`AISuperDefenseProbability`。
- `[General]` 的 13 个 `AIIonCannon*Value` 目标权重列表。
- `[AI]` 的 `AIForcePredictionFudge`。

`AllowBypassBuildLimit` 和 `[AITriggerTypes]` 末尾的难度开关已经按正序填写，无需再交换。不要反转按行为分配概率的 `AICapture*`、单位清单、伞兵数量或其他和难度无关的数组。战役取关卡难度，遭遇战取电脑实际生效的难度。电脑让步系数与联机槽位编码保持原有含义。

## AI 小队的建造上限

在 `rulesmd.ini` 或地图中，以下配置只允许困难电脑组队时忽略单位建造上限。

```ini
[GlobalControls]
AllowBypassBuildLimit=no,no,yes
```

默认值为 `no,no,no`。如需恢复原版三个难度均忽略上限的行为，填写 `yes,yes,yes`。仅改中等难度可在地图中写 `AllowBypassBuildLimit=,yes,`，空位沿用先前设置。该项不赋予玩家额外名额，也不会跳过工厂、科技或触发器自身的条件。

当 `BuildLimit=2` 且电脑已有一辆该型车辆时，需要再生产两辆的小队会被排除。将同一类型拆到两行仍会合计。正数按当前数量计算，包含对应部署形态。负数按该类型的累计生产记录计算，零禁止新造。战役允许用可征用的现有单位补足缺口。

建议用只包含一种限量车辆的小队验证。先让简单电脑达到上限，再移除一辆，检查它是否恢复组队。然后使用相同配置测试困难电脑，确认只有开启豁免的难度可以超限。

## Ares 3.0p1 模组逻辑修正

- `[GlobalControls] AllowParallelAIQueues=yes` 保留同类 AI 工厂并行生产。改为 `no` 时，同一所属方的同一生产类别仅允许一个工厂处理该类订单。陆地车辆工厂和船厂分开计算。
- 侦察机超武在自己的节内设置 `SpyPlane.Count=1`。此前依赖盟军伞兵种类数的模组需显式填写期望架数。核弹超武可设置 `SW.ActivationSound`，未填写时沿用 `[AudioVisual] DigSound`。
- 动画显式填写的 `Warhead` 生效。自定义 `Palette` 仍需为各剧场准备对应资源。移动光照的 `AlphaImage` 使用未压缩 SHP，方向帧取不超过总帧数的最大二次幂，例如 12 帧使用前 8 帧。
- 用扩展包替换 `missionsmd.pkt` 时检查资源优先级。`EXPANDMD##.MIX` 优先于 `LANGMD.MIX`。检查重复文件名及独立 PKT 的内容。

完整条目与人工复测建议见[模组逻辑修正核对表](ARES-MOD-FIXES.md)。

## 按类型设置建造时间

在单位或建筑节内填写。缺省值随当前规则或地图的全局设置变化。显式零值会保留，负值按未设置处理。

| 标签 | 默认值及作用 |
| --- | --- |
| `BuildTime.Speed` | `[General] BuildSpeed`，生产每 1000 资金所需的分钟数。显式设置后围墙不再叠乘 `WallBuildSpeedCoefficient`。 |
| `BuildTime.Cost` | 本类型 `Cost`，仅影响时间计算，实际购买与退款金额保持原规则。 |
| `BuildTime.LowPowerPenalty` | `[General] LowPowerPenaltyModifier`，乘以缺电比例后从 1 扣除。 |
| `BuildTime.MinLowPower` | `[General] MinLowPowerProductionSpeed`，缺电时的最低生产速率。 |
| `BuildTime.MaxLowPower` | `[General] MaxLowPowerProductionSpeed`，缺电时的最高生产速率。 |
| `BuildTime.MultipleFactory` | `[General] MultipleFactory`，每增加一家同类工厂乘一次，零表示不加速。船厂和战车工厂分别计算。 |

例如价格 1500 的单位使用以下设置时，基础建造时间为 1 分钟，扣款仍按 1500 计算。最终耗时还受国家倍率、`BuildTimeMultiplier`、供电、工厂数量和原有生产阶段最小间隔影响。

```ini
[MYUNIT]
Cost=1500
BuildTime.Speed=1
BuildTime.Cost=1000
BuildTime.LowPowerPenalty=0.5
BuildTime.MinLowPower=0.5
BuildTime.MaxLowPower=0.9
BuildTime.MultipleFactory=0.75
```

## 阵营与国家默认值

在 `rulesmd.ini` 或地图中，把人员与基地防御写进阵营节，把电厂和老兵建筑写进国家节。下面的类型名为示例，请替换成模组中已注册的类型。

```ini
[FourthSide]
Crew=M1
Engineer=MENGINEER
Technician=TECH
DefaultDisguise=M1
SurvivorDivisor=450
AI.BaseDefenses=MAPEPR,MAUMKH,MAHYST
AI.BaseDefenseCounts=2,4,7

[MyCountry]
Side=FourthSide
AI.PowerPlants=MAPOWR,MAAPWR
VeteranBuildings=MAPEPR,MAUMKH
```

- `Crew`、`Engineer` 和 `Technician` 分别指定普通残兵、建造厂可能产生的工程师和武装单位可能产生的技师。`DefaultDisguise` 指定默认伪装。人员字段可写 `<none>` 显式取消。建筑按退款金额除以 `SurvivorDivisor` 计算残兵，填 0 禁用。新增阵营未指定时沿用盟军的残兵、伪装、残兵除数和基地防御设置，工程师与技师沿用全局值。
- `AI.BaseDefenseCounts` 固定按**简单、中等、困难**填写。上例分别为 2、4、7。迁移 Ares 旧配置时请调换首尾项。短列表沿用最后一项。
- `AI.PowerPlants` 用于 AI 缺电时补建电厂。请保证至少一种候选在前期就满足建造条件。未指定时，第一阵营用 `GDIPowerPlant`，第三阵营用 `ThirdPowerPlant`，其余使用 `NodRegularPower` 和 `NodAdvancedPower`。开局建造队列仍由 `[AI]` 的 `BuildPower` 控制。
- `VeteranBuildings` 列出的建筑初始为老兵，侧边栏有老兵图标时使用该图标。地图中可写 `VeteranBuildings=<none>` 清空，省略标签保留原值。

## 阵营伞降与多人开局

```ini
[FourthSide]
ParaDrop.Types=M1,MJMY
ParaDrop.Num=6,2
ParaDrop.Aircraft=PDPLANE
Parachute.Anim=PARACH

[MyCountry]
Side=FourthSide
StartInMultiplayer.Types=M1,MJMY
StartInMultiplayer.WithConst=yes

[General]
StartInMultiplayerUnitCost=500
```

- 国家和阵营均可指定伞降清单。每层必须同时提供等长的类型和数量列表。普通伞降优先使用国家、阵营、全局默认值。美军伞降沿用美军清单。运输机另行继承，地图小队也可使用。伞降动画像其他规则一样按单位、国家、阵营、全局顺序取值。
- 开局清单支持步兵与载具，填 `<none>` 取消额外单位。只用正造价单位，避免预算无法耗尽。启用基地且设置 `WithConst` 时直接放置首个可用建造厂。省略固定单价时按参战方可用类型去重计算均价。
- 实现依据为本地 3.0p1 的 `sidescountries/defaultside`、`defaultcountry`、`startinmultiplayer`、`customizableparachuteanimations` 与 `superweapons/types/paradrop`。类型名在规则加载时解析。每次投送按清单创建乘员，一次连接整条乘员链，避免逐次清点。开局复用一次收集的各方候选表，显式清单只读所列类型，默认清单需检查类型所属方和科技等级。未设单价时使用临时集合去重，避免跨局维护索引。存读档和移除类型只处理关联清单。

## 矿车、矿场与基地建造数量

- `Harvester.LongScan` 与 `Harvester.ShortScan` 按格设置搜索范围。奴隶使用自身短程值。奴隶矿场可设 `Harvester.ScanCorrection`。矿车的 `Harvester.TooFarDistance` 覆盖预订矿场的最远距离。移动奴隶矿场的 `Harvester.KickDelay` 单位为帧，填 -1 可关闭自动唤醒。省略时使用原全局设置。
- 在 `artmd.ini` 矿场图像节中填写 `DockUnloadCell=3,1` 和 `DockUnloadFacing=8`。前者是相对矿场原点的格偏移，必须可通行，后者是 0 至 31 的朝向。示例是默认值。
- 建筑节中 `AIBuildCounts=1,2,3` 和 `AIExtraCounts=0,1,2` 按简单、中等、困难设置基础建造数量与随机额外数量上限。此例困难时规划 3 至 5 座。基础数最低为 1，额外上限最低为 0。只在编制基地队列时记录需要额外建造的项，在首座之后随机插入各副本。复用已有入队路径，无配置时无额外队列扫描。依据 3.0p1 的 `harvesters`、`buildings/refineries`、`buildings/buildcount`。

## 多人国家选择

- 在国家节中使用 `ListIndex` 排序。默认值为 100，值相同按注册顺序排列。负数隐藏手动选项，仍可参与随机选择。`MenuText.Status` 接受 CSF 标签，`File.Flag` 接受 PCX 文件名。未设置时沿用原有提示与旗帜。
- `RandomSelectionWeight` 默认 1，设为 0 可排除玩家随机抽取。`AIRandomSelectionWeight` 省略或为负时继承玩家权重。所有候选权重都为零时回退到首个多人国家。
- 保留现有多人协议的槽位约束，候选来自注册索引 0 至 15 内的 `Multiplay=yes` 国家。仅在创建选择框和开局抽取时读取候选，使用定长临时表，避免逐帧维护排序和权重缓存。参见 Ares 3.0p1 的 `sidescountries`。

## x64 生产前置条件与逆向工程

依据 Ares 3.0p1 的 `new/prerequisites.html`、`new/reverseengineerlogic.html` 和 `new/buildings/spyeffects.html`。以下类型与国家名仅为示例，须先在对应类型表中注册。

### 前置条件

```ini
[GenericPrerequisites]
NAVALYARD=GAYARD,NAYARD,YAYARD
POWER=GAPOWR,NAPOWR,YAPOWR

[General]
PrerequisiteNavalyardAlternate=MCV,ENGINEER

[EXAMPLE]
Prerequisite=NAVALYARD,POWER
Prerequisite.Lists=1
Prerequisite.List1=GAPILE,GATECH
Prerequisite.Negative=GASPYSAT
Prerequisite.RequiredTheaters=SNOW,NEWURBAN
Prerequisite.StolenTechs=0,31

[LAB]
SpyEffect.Custom=yes
SpyEffect.StolenTechIndex=0,31
```

- 同一列表中的各项需全部满足，任一列表满足即可。额外列表从 1 编号，`Prerequisite.List0` 会覆盖主列表。空列表恒成立，漏写主列表或声明过多列表会意外开放生产。未知建筑名无法满足该项。
- 每个组只需满足一个成员。重定义 POWER、FACTORY、BARRACKS、RADAR、TECH 或 PROC 只替换该组的建筑成员。已装升级也可作条件。备用项接受已注册的步兵、车辆和飞机，键名中的组名仅首字母大写。分层读取时，替换建筑成员不会清掉备用项。
- 战区默认全部允许，可填 TEMPERATE、SNOW、URBAN、DESERT、NEWURBAN 和 LUNAR。拥有任一禁止建筑会阻止生产。`PrerequisiteOverride` 不能绕过战区、禁止建筑和新式被盗科技要求。
- 科技编号为 0 至 31，要求的编号必须全部获得。成功渗透启用自定义效果的敌方建筑后，渗透方累积该建筑授予的编号。自定义效果替代原版渗透行为，本模块只接入科技授予与逆向工程重置。
- AI 建造规划仅检查已完成的计划前缀，已安装升级与非建筑备用项使用实际持有数。普通生产判断保留原版对 AI 正向建筑前置条件的豁免。

### 国家与图纸

```ini
[EXAMPLE]
FactoryOwners=Americans,French
FactoryOwners.Forbidden=French

[INTEL]
FactoryOwners.HasAllPlans=yes

[ANNEX]
FactoryOwners.Permanent=yes
```

工厂按最初建造者或预置建筑最初所有者的国家计算。允许与禁止名单必须由同一个候选来源同时满足。每家自带本国图纸，有父国家时使用父国家。持有 `HasAllPlans` 建筑期间可获得其原属国全部工厂类别的图纸。占领 `Permanent` 建筑或带该标记升级的建筑可永久取得原属国图纸。AI 仅对建筑产品忽略国家名单。国家位集沿用引擎的 32 位表示。

### 逆向工程

```ini
[GRINDER]
Grinding=yes
ReverseEngineersVictims=yes
SpyEffect.Custom=yes
SpyEffect.UndoReverseEngineer=yes

[DONOR]
CanBeReversed=yes
ReversedAs=EXAMPLE
```

回收步兵或车辆时，建筑所属玩家获得被回收类型的生产权限。`CanBeReversed` 默认为 yes，`ReversedAs` 可改为另一个已注册的类型，包括建筑。首次获得时刷新生产状态并通知本地玩家。逆向工程可以跨过常规科技、国家、被盗科技及正向条件，仍检查战区、禁止建筑、生产设施类别、海陆条件和建造上限。自定义渗透可清除被渗透方的逆向记录，不清除其普通科技或永久图纸。

### 生命周期、成本和测试

- 规则层加载时枚举本层组名，按名称合并到稳定编号，重建组成员及替代列表。每个组名最多 63 字节，列表读取缓冲区为 2048 字节。运行期按编号取组，仅读取当前产品涉及的列表和成员，找到满足项即短路。计划中的建筑没有实有计数，因此 AI 按需在已完成的计划前缀中查找。上述检查都不扫描全图对象。
- 复用建筑生命周期索引，按屋主、工厂类别和原属国家计数，最后一个来源失去时清位。永久图纸只需在占领或安装升级时检查本建筑最多三个升级槽。生产判断使用位掩码和现有持有量计数。
- 逆向记录按类型类别和注册序号定位到玩家位集，首次触及高编号时扩容并清零新增字。同步校验按已使用的字数及配置列表长度计算。组、列表、科技和图纸随当前版存档保存，`ReversedAs` 通过指针恢复机制重新绑定。读取时检查组成员范围，临时图纸随建筑索引恢复。
- `tools/test-native-ares.ps1 -Suite production` 中的 `requirements_check.inc` 覆盖玩家与 AI 条件、科技首尾位、备用组、升级授权、逆向与渗透重置、组与列表序列化。仍需实机验证侧栏刷新、回收动作及完整对局存读档。

## x64 工厂、克隆、学院与建筑规则

规则对照 Ares 3.0p1 的 Factories and Cloning、Academies、Factory Plant Effect、Buildup and Sell Time 和 Extending Base Space of the AI。以下节名用于演示，需替换为已注册的类型。示例只列出相关字段。

### 指定生产地点

```ini
[KENN]
Factory=InfantryType
Factory.ExplicitOnly=yes

[DOG]
Prerequisite=KENN
BuiltAt=KENN
```

步兵和载具可在 `BuiltAt` 中指定多个建筑类型。出厂时按所属方已有建筑的顺序，选取首个符合条件且空闲的工厂。原有生产类别、陆海区分和所属方检查仍适用。省略列表时沿用原有主工厂选择，但跳过 `Factory.ExplicitOnly=yes` 的工厂。设置专用工厂时请同时检查生产前提，`BuiltAt` 不会自动补充 `Prerequisite`。

### 克隆

```ini
[COPYBAY]
CloningFacility=yes
WeaponsFactory=yes
Naval=no

[TRUCK]
Cloneable=yes
ClonedAt=COPYBAY
ClonedAs=TRUCK2
```

- 生产成功后，同一所属方的每座可用克隆设施各尝试免费提供一份副本。出入口被堵时丢弃该副本，不退款。副本不会触发下一轮克隆。
- 默认允许克隆。未指定 `ClonedAt` 时，步兵使用 `Cloning=yes`，载具使用 `CloningFacility=yes` 且 `Naval` 相同的建筑。显式列表会替换这两条默认规则。`Cloneable=no` 会禁止所有克隆。
- 克隆设施不能同时配置生产类别 `Factory`。请按建筑的出口类型设置 `WeaponsFactory` 或相应兵营标记。正在建造、出售、离场、卸载或断电的设施暂不提供副本。
- `ClonedAs` 仅支持步兵替换为步兵、载具替换为载具。省略或类型不符时使用原类型。

### 学院

```ini
[SCHOOL]
Academy.InfantryVeterancy=0.5
Academy.AircraftVeterancy=2
Academy.VehicleVeterancy=1.25
Academy.BuildingVeterancy=1
Academy.Types=DOG,TRUCK,TRUCK2,PLANE,TOWER
Academy.Ignore=TRUCK2
```

新对象初始化时，只有 `Trainable=yes` 才能获得经验。多个学院取最高值，保留已有的更高经验。1 为老兵，2 为精英，允许小数。未指定的经验默认 0。载具先检查 `ConsideredAircraft=yes` 并使用飞机经验，其次检查 `Organic=yes` 并使用步兵经验，其余使用载具经验。`Academy.Types` 为空时适用所有类型，`Academy.Ignore` 优先排除。

### 工业工厂与建筑选址

```ini
[TRUCK]
FactoryPlant.Multiplier=0.5

[SCHOOL]
AIBaseNormal=no
AIInnerBase=yes
BuildupTime=0.1
SellTime=0.05
```

- 各类可生产对象均可调节工业工厂的折扣。新价格系数为 `max(0, 1 + (原工业系数 - 1) × 倍率)`。例如原系数为 0.6，设置 0.5 后为 0.8。默认倍率 1，0 取消折扣，-1 反转折扣。按造价计算的退款同步调整，显式 `Soylent` 保留原有计算方式。
- `AIBaseNormal` 控制 AI 是否依靠该建筑扩展基地空间。缺省时沿用引擎判断，包括可反部署的资源采集建筑例外。`AIInnerBase` 控制 AI 是否优先选择靠近基地中心的合适位置，默认跟随 `CloakGenerator`。玩家的 `BaseNormal` 不变。
- 建造和出售动画时长按游戏分钟填写。`SellTime` 缺省时使用建筑的 `BuildupTime`，后者缺省时使用 `[General]` 的全局设置。按帧数换算为整数逻辑帧间隔，最小为 1，避免过短的时长造成跳帧。

### 性能与验证

工厂分流复用原有工厂选择和改道流程。INI 加载时解析列表，按类型编号生成位集，运行时每次成员判断只查一个字。加载规则和生成校验值时需分别处理配置项及其位集，以保留全部有效内容。存档保存位集并恢复克隆替换类型的引用。读档后通过已有建筑索引重建各方的设施集合。

学院只在可训练对象初始化时检查所属方的学院，达到精英即停止。克隆只在步兵或载具生产成功时检查所属方的候选设施。每座建筑的经验过滤规则、出口和运行状态可能不同，单一计数无法替代逐设施判定。索引随建筑入场、离场和易主更新，克隆回调后按序号继续，避免迭代器失效。没有新增每帧全场扫描。

自动测试见 [factories_check.inc](game/factories_check.inc)，由生产规则测试入口调用。实机可用两个专用工厂验证第一座忙碌时的分流，堵住克隆出口核对资金，再占领学院检查双方新生产单位的经验。建售动画和 AI 实际落点仍需在有对应素材与地图的游戏中确认。

## 矿石仓储与建筑产钱

对应 [Ares 原生集成计划](ARES-INTEGRATION.md) 的 3.2。配置依据为 Ares 3.0p1 的 `new/tiberium/storage.html`、`new/tiberium/spill.html` 和 `new/buildings/producecash.html`。以下为 `rulesmd.ini` 或地图中的示例，节名换成 MOD 现有类型。

### 仓储和溢出

```ini
[General]
Message.SilosNeeded=TXT:SILOSNEEDED

[MYREF]
Refinery=yes
Refinery.UseStorage=yes
Storage=40
PipScale=Tiberium
TiberiumSpill=yes

[MYSILO]
Storage=100
PipScale=Tiberium
TiberiumSpill=yes

[MYMINER]
Storage=20
TiberiumSpill=yes
```

- `Refinery.UseStorage` 默认 `no`，卸矿直接入账。启用后，矿石进入所属方可用仓库，超出容量的部分丢弃。净化器奖励始终直接入账。非战役电脑玩家仍直接获得资金。能反部署的矿厂（如奴隶矿厂）和处理藤蔓的建筑不参与矿石仓储。
- 储存建筑需要正数 `Storage`。有 `Refinery=yes` 或 `ResourceDestination=yes` 的建筑还需要 `Refinery.UseStorage=yes`，纯仓库无需此项。`PipScale=Tiberium` 按该建筑自身的库存绘制，普通矿石为黄色，宝石为蓝色。
- 消费先扣现金，再按所属方收益倍率扣除库存，整份矿石的找零退回现金。占领时库存随建筑转移，出售时按库存折现一次，销毁时立即移除对应容量与余额。处于销毁动画中的仓库不再接收矿石。
- 本方有启用仓储的矿厂时，容量超过 50 且剩余不足 30，或容量不超过 50 且已满（含零容量），会触发 `EVA_SilosNeeded`。提示复用原有 EVA 冷却。MOD 需要提供该事件及音频。`Message.SilosNeeded` 默认无文字，填写 CSF 标签后，地图若要隐藏提示，可改用内容为空的 CSF 标签。
- `TiberiumSpill` 默认 `no`。启用且 `Storage` 为正时，建筑被毁会按实际库存种类逐份尝试散落。移动单位按装载比例在自身格与周围八格尝试散落第一种资源，最多为 9 份和自身容量中的较小值，空载时不生成。免疫矿车规则下跳过移动单位散落。格子是否能接收资源由地图判定。

### 建筑与升级的独立收入

```ini
[AudioVisual]
DisplayCreditsDelay=0.02

[MYDERRICK]
ProduceCashStartup=-100
ProduceCashDelay=60
ProduceCashAmount=20
ProduceCashDisplay=yes

[MYUPGRADE]
ProduceCashStartup=10
ProduceCashDelay=90
ProduceCashAmount=35
```

`ProduceCashDelay` 使用逻辑帧，正数启用周期结算。`ProduceCashAmount` 可以为负。主体和已安装的各升级单独计时，主体没有启动金或没有周期收入也能使用升级的收入。断电等导致建筑无法运作时，跳过到期结算。移除升级会取消对应计时。

安装升级时结算该升级的 `ProduceCashStartup`。占领建筑时合并主体和在场升级的启动金，向新所属方结算，并重置计时。负数最多扣至余额为零，余额不足不阻止占领或安装。`MultiplayPassive=yes` 的所属方不参与收支。

`ProduceCashDisplay` 默认 `no`，只读取主体的显示开关。本方和观察者可以看见上浮的收支数字，绿色表示收入，红色表示支出。`DisplayCreditsDelay` 单位为分钟，默认 0.02，相邻显示之间合并实际收支。

### 性能和存档

- 每个所属方保留可用仓库与有货仓库两个表头和一个矿厂计数。每座建筑内嵌两组双向链接及登记标志。激活、离场、占领和库存状态切换只需修改相邻链接，无堆分配。每次卸货和消费只访问本次实际存取的仓库及其至多四个资源槽。一次操作跨仓时必须修改所涉及的每座建筑，才能保持各仓库的显示、转移和损失一致。逐份扣款或扫描所有建筑的开销更高。
- 散落仅在销毁时执行。建筑每份库存需要独立的同步随机落点及地图判定，合并落点会改变结果与随机序列。移动单位最多尝试九格，耗尽可散落数量后提前停止。
- 每座建筑的产钱状态使用八个整数，包含三个升级期限和最近到期帧。仅在安装、移除、占领或到期时检查至多三个升级槽，避免每帧重复检查各升级。维护单独的任务队列还需要处理删除、所有权转移与读档定位。显示文本使用栈缓冲区。
- x64 存档随对象保存库存、计时和显示状态，读档时通过 Swizzle 恢复表头及相邻链接。游戏校验包含库存、索引顺序与计时数据。沿用项目存档版本检查，旧版存档不兼容。

自动检查见 [income_check.inc](game/income_check.inc)。实机核对时可分别检查满仓提示、混合矿石的颜色、销毁散落、占领和出售，再叠加周期不同的两个升级，确认浮字汇总及存读档后的下一次收入。

## 初始载员

在载具、飞机或建筑节设置 `InitialPayload.Types=GI,E1` 和 `InitialPayload.Nums=2,1`。类型允许重复，数量省略时每项 1 个，短列表重复最后一个数，非正数跳过。仅首次成功入场时按剩余空位生成，卸客、重新入场或读档不会再次补充。

- 普通运输工具可装步兵或载具。初始配置按人数限制，需由 MOD 作者核对 `Size` 与 `SizeLimit`。禁止把本身配置了初始载员的类型作为乘员。
- 驻军建筑按 `CanBeOccupied` 与 `MaxNumberOccupants` 处理，吸收建筑按 `InfantryAbsorb` 与 `Passengers` 处理。两种建筑仅接收步兵。
- 读取配置、引用移除、校验和存档只处理本清单。首次入场必须逐个创建乘员，普通乘员一次连接整条链，避免每添加一人都重新计数。

## 弹药和机场装填

- 步兵、载具和建筑的武器节可用 `Ammo` 指定每次消耗，默认 1。设为 0 不消耗也不重启装填计时，负值回退 1。弹药不足时禁止发射。
- 在单位节设置 `ReloadAmount`、`EmptyReloadAmount` 指定单次和空仓装填量。前者默认 1，后者默认继承前者。可为负数，空仓时非正值无法恢复。
- `NoAmmoAmount` 默认 0。弹药小于等于该值时，`NoAmmoWeapon=0` 或 `1` 指定主、副槽，默认 -1 关闭。部署开火槽优先。
- 飞机沿用原扣弹规则。飞机节 `ReloadRate` 以分钟为单位，省略或负值继承全局，最短一帧。复用各机装填计时和原有泊位服务，在已连接的泊位中取最近期限，避免另建计时表或逐帧扫描全场飞机。

## 矿石伤害与治疗

- `[General]` 的 `TiberiumDamageEnabled` 和 `TiberiumHealEnabled` 默认均为 no。全局 `TiberiumHeal` 以分钟填写，默认相当于 68 秒。`URepairStep` 默认 5。
- 单位节 `TiberiumProof` 仅步兵默认 no，`TiberiumHeal` 默认 no。支持老兵能力 `TIBERIUM_PROOF`、`TIBERIUM_HEAL`。未指定 `TiberiumRemains` 时，全局和单位均启用治疗才在死亡时留下矿石。
- 矿种节 `Damage` 默认取 `Power/10` 与 1 中较大者，填 0 禁用。`Warhead` 默认使用全局 C4 弹头。`Heal.Delay` 单位为分钟，`Heal.Step`、`Heal.IStep`、`Heal.UStep` 分别设置飞机、步兵、载具的恢复量。
- 全局 `TiberiumTransmogrify` 默认 0，单位可覆盖该概率。地图需在 `[Basic]` 明确指定 `TiberiumDeathToVisceroid=yes` 才会变异。
- 关闭两个总开关时跳过处理。不同移动方式的进入格通知不一致，因此在已有单位更新中以两个短整数记录上个格子，跨格才检查伤害，治疗按帧间隔计算。残矿仅在死亡时检查至多八个邻格。合并只查询同格占用链，避免全场搜索。

## 击毁奖励

```ini
[General]
BountyEnablers=REWARDHQ

[AudioVisual]
BountyDisplay=yes

[HUNTER]
Bounty=yes
Bounty.Display=yes

[TARGET]
Bounty.Value=100
Bounty.VeteranValue=150
Bounty.EliteValue=200

[COUNTRY]
GivesBounty=yes
```

- 在破坏登记入口按击毁者与受害者结算，包含碾压。友军不结算，同一目标不会重复结算。国家 `GivesBounty=no` 使其所属目标不提供奖励。负数最多扣至可用余额为零。
- `Bounty.Value` 重置三个等级，然后应用同层的 `Bounty.RookieValue`、`Bounty.VeteranValue` 和 `Bounty.EliteValue`。金额默认 0。
- `BountyEnablers` 留空无需特定建筑。非空时须拥有至少一种所列建筑。只有满足奖励条件时才按清单查询已有持有量和升级索引，找到即停，不额外维护全局缓存。
- `Bounty.Display` 继承全局 `BountyDisplay`，默认关闭。仅本方或观察者显示实际收支。画面只保留最近 64 条、每条 30 帧，绘制时只投影存活的文字。浮字不引用已销毁对象，不写入存档。

## 存档

本批修改涉及初始载员、弹药、矿石效果和击毁奖励。x64 存档布局更新为 `0x64000013`。请重新开局。游戏只加载格式和布局版本均与当前程序一致的存档，旧档不做转换。
