# 对局规则

[项目首页](../../README.md) · [玩家手册](../../docs/play.md) · [公共类型](include/app_game.h)

`sd_game_t` 持有一局游戏，`sd_state_t` 描述可同步的状态。现场端负责推进时间和判断操作，专家端从同步状态恢复题面。这里的规则不访问屏幕、传感器或无线驱动，主机程序也能直接调用。

## 跟一局接线

1. [app_game.c](app_game.c) 中的 `sd_init_seeded` 创建对局。周期调用 `sd_step`，传入链路状态和经过的毫秒数。配对、准备、分离确认、解题、放电和结算共用这条时间线。
2. [wires.c](wires.c) 根据种子生成编号、电池、FRK 灯和线色。现场面板和专家手册读取同一题目的不同部分。
3. `sd_apply` 接收带局号和操作序号的输入。读取剪线逻辑时，注意区分线的显示顺序、玩家选中的线和规则算出的答案。结果写入状态，界面只负责画出断点或提示。
4. 全部卡片完成后进入放电。`sd_vent_deal` 生成颜色和方向表，`sd_contact_edge` 根据角色、搭档颜色和累计失误数求出本机要用的边。
5. [records.c](records.c) 的 `sd_stars` 计算星级，`sd_record` 写入本局成绩，`sd_merge` 分别合并非零最短用时与最高星级。练习和自由挑战不会覆盖战役记录。

## 模块和题目

| 文件 | 负责的规则 |
| --- | --- |
| [operations.c](operations.c) | 难度组、合法卡组、四字符挑战码、自由组题和设置 |
| [runes.c](runes.c) | 符文表与按键顺序 |
| [tactile.c](tactile.c) | 重力按钮姿态、松手时机、脉冲节拍与频段 |
| [firewall.c](firewall.c) | 信标、墙、闸门和巡逻激光 |
| [sync_lock.c](sync_lock.c) | 横纵轴轨迹、障碍与同步按键 |
| [maze.c](maze.c) · [maze_maps.c](maze_maps.c) | 运动、连续碰撞、复位点、地图几何与运动周期 |

显示关号用 `sd_level`，存档索引用 `mission`。大厅按 `sd_tier` 显示难度。随机战役在确认开局时取样，之后按 `sd_deck` 读取实际模块。把规则挂在模块类型上，可以让同一模块同时出现在固定关、随机战役和自由挑战中。

改动一个模块时，同时核对[界面](../app_game_runtime/README.md)、[同步](../app_game_sync/README.md)和相应的[规则用例](../../tests/host)。
