# 磁吸与无线配对

[项目首页](../../README.md) · [设备接口](include/app_link.h) · [对局同步](../app_game_sync/README.md)

[app_link.c](app_link.c) 管理两颗磁传感器、ESP-NOW 通信和振动。设备回调把消息投进队列，由链路任务统一更新状态。界面读取快照，需要重新校准时通过 `app_link_request_recalibration` 提交请求。

## 磁吸组队

[snap_mag.c](snap_mag.c) 处理磁场采样，[snap_dock.c](snap_dock.c) 判断接触与释放。两台设备各自报告本机贴合的边，再由 [snap_link](../snap_link/snap_link.c) 确认搭档和本次连接。持续吸合只应产生一次接触，释放后才能产生下一次。

调试方向时先明确参考系。左、右、顶、底都相对本机屏幕定义。两台设备朝向相反时，本机右边可能与搭档的右边贴合。判断两边是否符合当次放电要求由[游戏规则](../app_game/app_game.c)完成。

## 无线组队

[snap_wireless.c](../snap_link/snap_wireless.c) 维护邀请、确认和退出。配对页上两人分别长按「无线组队」发出邀请。配对成功后使用独立会话，磁吸校准与接触计数不变。无线放电时，游戏层收集两次滑动，再按颜色表核对双方各自提交的方向。
