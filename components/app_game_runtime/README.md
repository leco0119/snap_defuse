# 双屏界面与手势

[项目首页](../../README.md) · [视图接口](include/sd_view.h) · [对局规则](../app_game/README.md)

在 [screens.c](screens.c) 中搜索 `sd_render_view`，可以看到一台设备怎样根据阶段、角色和当前面板选择画面。`sd_view_t` 汇集绘制需要的状态。每端绘制一张 480 × 480 的 RGB565 画面。模拟器把两张画面放在一起显示。

## 从手势到画面

- `sd_gesture` 处理按下、移动和松开。剪线需要选中一行并横向划动。手册标记留在专家本机，真正影响对局的命令交给[同步层](../app_game_sync/README.md)。
- `sd_render_update` 决定本帧需要重绘的区域。动态场景要覆盖物体移动前后的区域，避免光束或小球残影。[显示层](../app_display/README.md) 负责把结果送到面板。
- [sd_theme.h](sd_theme.h) 定义颜色语义。[paint.c](paint.c) 绘制基本图形和字形，[illustrations.c](illustrations.c) 绘制插图。中文文案改动后需要[重新生成字形表](../../docs/development.md#启动双屏模拟器)。

## 修改一块面板

大厅与自由组题看 [operations_view.c](operations_view.c)，双人放电看 [vent_view.c](vent_view.c)。解题面板按模块拆分为[符文](rune_view.c)、[触觉](tactile_view.c)、[防火墙](firewall_view.c)、[同步锁](sync_view.c)和[红外迷宫](maze_view.c)。

绘制专家手册时，保留玩家需要口头交换的线索。比如现场端显示编号，专家端解释如何用最后一位做判断。迷宫则需要两端以相同朝向绘制同一时刻的光束，只让角色、倾角与操作提示随本机变化。
