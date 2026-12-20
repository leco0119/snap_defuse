# 屏幕与触摸

[设备主循环](../app_play/README.md) · [游戏显示接口](include/game_display.h)

[app_display.c](app_display.c) 封装面板、触摸、旋转和像素格式。[game_display.c](game_display.c) 接收游戏绘制的 RGB565 帧。触摸采样与画面传输独立进行。

- `game_display_start` 初始化面板和缓冲区。第一帧需要绘制完整的 480 × 480 区域。
- `game_display_exchange` 在传输任务空闲时交出绘制完成的缓冲区，返回一个供下一帧使用的缓冲区。渲染端要完整覆盖本次提交的区域。
- `game_display_present` 提交全帧时跳过没有变化的行组。`game_display_present_area` 只传输指定矩形，传输完成后再更新对应的前台区域。

界面绘制和触摸命中区域由 [app_game_runtime](../app_game_runtime/README.md) 管理。修改迷宫的局部重绘时，应同时考虑球、激光端点、轨迹和提示文字。
