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

## 存档

本次新增难度配置后，x64 存档布局更新为 `0x64000007`。请重新开局。游戏只加载格式和布局版本均与当前程序一致的存档，旧档不做转换。
