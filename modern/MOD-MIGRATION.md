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

## 存档

本批修改涉及建造时间、阵营默认值和国家建筑配置。x64 存档布局更新为 `0x64000011`。请重新开局。游戏只加载格式和布局版本均与当前程序一致的存档，旧档不做转换。
