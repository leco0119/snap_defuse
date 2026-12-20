# 应用入口

ESP-IDF 从 [main.c](main.c) 的 `app_main` 启动。它先执行 ESP-Iris 启动探测，初始化 NVS 和更新支持，再调用 [app_play_start](../components/app_play/app_play.c) 启动游戏。

组件依赖见 [idf_component.yml](idf_component.yml)，闪存布局见 [partitions.csv](../partitions.csv)。继续阅读[设备主循环](../components/app_play/README.md)或[源码构建](../docs/development.md#构建固件)。
