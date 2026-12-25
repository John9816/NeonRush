# NeonRush 1.3.0 架构重构记录

## 审计基线

审计时工作区干净，分支为 `main`，HEAD 为 1.2.5。仓库约 108 个已跟踪文件。主要源码规模如下。

| 区域 | 文件 | 行数 | 观察 |
|---|---|---:|---|
| C++ 游戏核心 | `game.cpp` | 3523 | Game、赛道初始化、更新、渲染调用与63 个 JNI 导出位于同一文件 |
| Java 页面与流程 | `MainActivity.java` | 3819 | 生命周期、菜单、比赛、工坊交互、设置和更新流程集中在 Activity |
| Java HUD | `HudView.java` | 1124 | HUD 绘制和数据消费较大 |
| Java 工坊 | `WorkshopOverlay.java` | 871 | 视图构建和交互集中 |
| 更新 | `UpdateManager.java` / `UpdateManifest.java` | 767 / 525 | 更新流程与协议实现相对独立 |
| C++ 资源/渲染 | `carasset.cpp` / `glrender.h` | 2439 / 1047 | 模型装载和 GLES 渲染复杂，头文件实现比例高 |

主要问题如下。

- `game.cpp` 将模拟、场景状态、渲染和 JNI 访问耦合在一个翻译单元，全局 `Game g` 是跨系统共享状态中心。
- 每帧通过 `nativeFrame(dt)` 顺序执行更新和渲染，模拟步长受帧间隔影响。输入使用原子打包，状态命令使用互斥锁，但状态读取仍由多个细粒度 JNI getter 完成。
- `MainActivity` 同时承担多个页面和控制流程，原生接口声明也集中于该类。
- 车辆、赛道、工坊选项已有部分表驱动基础，但数据仍分散于 C++/Java 常量和场景代码中，增加内容仍需修改核心代码。
- 已有 C++、Java、Android instrumentation 和 Python 资产测试，覆盖关键机制及兼容性，不过缺少模块边界和固定步长回归测试。

## 目标架构

1. 引擎层管理 GLES 资源与上下文生命周期、输入、资源句柄和音频抽象。
2. 游戏层管理车辆物理、赛道数据、AI 和比赛规则，使用固定步长模拟并与渲染帧解耦。
3. 表现层消费只读 HUD 快照，负责镜头、HUD 数据和效果。
4. Java 使用统一状态协调器，并将菜单、工坊、设置、HUD、更新流程交给独立控制器。JNI 聚合为生命周期/命令、输入、状态快照和内容配置等少量通道。
5. 车辆、赛道及配件以带版本的数据表描述，兼容既有存档键及在线更新协议。

## 迁移与验证顺序

1. 抽取赛道内容表，更新版本至 1.3.0（versionCode 9），运行既有离线测试和 NDK 编译。
2. 拆分原生编译单元。原生会话持有游戏、同步锁和 AssetManager 引用，比赛采用既有的 1/120 秒和最多 6 步预算。镜头和粒子仍随渲染帧更新，AI 和效果使用独立随机数状态。
3. 拆出菜单、工坊、设置、HUD 和更新控制器。Activity 统一处理生命周期、比赛状态切换和输入。使用 Android 36 接口库编译主源码和设备测试源码。
4. 合并比赛/工坊命令和比赛状态快照。GL 线程在 EGL 重建时恢复渲染器、车辆资源、静态网格和车牌纹理，保留原生会话的比赛状态和配置。
5. 复跑离线测试、Java 编译、arm64 原生链接和 JNI 符号核对。各阶段可独立审阅，未创建提交。

## 风险与兼容策略

- 1.2.4/1.2.5 的操控参数原样保留。积分时序、倒计时和 AI 随机序列有变化，仍需在同一设备上对比转向、漂移、弹射与长帧响应。
- apex、ws_* 和设置存档键及已有车辆编号保持。车模专属几何与材质、Java 菜单目录仍包含内容特定逻辑，增加新内容可能需要修改这些位置。
- UpdateManifest、UpdateManager、UpdateApkProvider 未修改。更新页面和安装授权移至 UpdateController，真实下载、强制更新和系统安装需要设备验证。
- EGL 资源随上下文销毁并在 GL 线程重建。保留 CPU 赛道与比赛状态，内存、帧率和上下文恢复效果尚无设备数据。

## 交付汇报

| 区域 | 新增或修改 |
|---|---|
| 原生引擎与桥接 | 新增 engineframe.cpp、fixedstep.h、nativebridge.cpp，调整 CMake 编译目标 |
| 游戏与内容 | 缩减 game.cpp，新增 game.h、race.cpp、track.h、trackdata.h、vehiclecatalog.h。carcustom.h 的轮毂色、底盘灯和排气色改为按原索引排列的表 |
| 表现 | 新增 camera.cpp、raceview.cpp、trackscene.cpp、racesnapshot.cpp 和 racesnapshot.h |
| Android | 缩减 MainActivity.java，新增 MenuController、WorkshopController、SettingsController、HudController、UpdateController 和 RaceSnapshot |
| 构建与测试 | 修改 app/build.gradle.kts，新增 scripts/test-offline.sh 和 tests/fixedstep_test.cpp |

无文件删除。未构建 APK，未提交 Git。

### 验证结果

- 5 组 C++ 测试通过，含新增固定步长、暂停余量重置、追帧上限、3 条实际赛道和加速带数量检查。
- 22 项 Python 资源检查和 3 组纯 JVM 测试通过。JVM 测试覆盖陀螺仪、触控和更新清单。
- Android 主源码与 instrumentation 源码以 Java 17 目标编译通过。NDK arm64-v8a 编译并链接成功，29 个 JNI 导出与 Java 声明一致。
- Gradle Wrapper 下载超时，原生验证改用本机 CMake/NDK。ADB 无连接设备，未运行 instrumentation。

### 未验证项与后续建议

先在设备对比 1.2.5 和 1.3.0，覆盖操控手感、后台恢复、EGL 重建、三档画质、旧包升级和真实更新流程。C++ 的比赛、渲染与资源仍共享 Game 状态，Java 控制器仍依赖 Activity 的部分状态与视图工厂，数据也未统一成跨语言目录。后续可继续缩小这些依赖，并用录制输入验证完整比赛的可重复性，为联机同步做准备。
