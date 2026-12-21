# 极夜狂飙（NeonRush）

Android 原生赛车原型：Java 全中文界面与多点触控，C++17 / OpenGL ES 2.0 赛车模拟和渲染。

## 当前功能

- 计时挑战、六车街头竞速与淘汰挑战。
- 左右转向、手动油门、刹车、氮气及可切换自动油门。
- 暂停、后台恢复、键盘组合操作；全中文菜单、车辆资料、HUD 与结算。
- 离线 glTF 车辆及 PBR 基础材质、程序化封闭赛道。

当前模型仍为 ToyCar，场景尚非写实城市；已批准的写实车模与城市街头升级尚未实施，不能视为已完成。

## 构建

需要 JDK 17 或更新的兼容版本、Android SDK 36、NDK 28.2.13676358、CMake 3.22.1。项目目前构建 arm64-v8a APK。

在项目根目录创建不提交的 `local.properties`：

```properties
sdk.dir=/your/android/sdk
```

```sh
./gradlew :app:assembleDebug
./gradlew :app:assembleDebugAndroidTest :app:lintDebug
```

输出：`app/build/outputs/apk/debug/app-debug.apk`。

## 测试

```sh
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v
c++ -std=c++17 -O2 tests/raceinput_test.cpp -o /tmp/raceinput-test
/tmp/raceinput-test

adb install -r app/build/outputs/apk/debug/app-debug.apk
adb install -r app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk
adb shell am instrument -w com.neonrush.game.test/com.neonrush.game.RaceControlInstrumentation
```

已执行 20 项真机场景、5 项资源测试、原生输入边界/并发测试以及 Debug 构建和 Lint。厂商限制系统取消事件注入，因此该项采用应用窗口内分发测试；结算中文检查不代表完整跑完三圈。详见 [GAMEPLAY.md](GAMEPLAY.md)。

## 资源与授权

第三方模型和库的来源、许可及限制见 [VEHICLE_ASSETS.md](VEHICLE_ASSETS.md) 和 `app/src/main/assets/THIRD_PARTY_NOTICES.txt`。本机 SDK 配置、构建产物、密钥及缓存不提交。
