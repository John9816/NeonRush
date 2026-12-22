# 极夜狂飙（NeonRush）

Android 原生赛车原型：Java 全中文界面与多点触控，C++17 / OpenGL ES 2.0 赛车模拟和渲染。

## 当前功能

- 计时挑战、六车街头竞速与淘汰挑战。
- 左右转向、手动油门、刹车、氮气及可切换自动油门。
- 暂停、后台恢复、键盘组合操作；全中文菜单、车辆资料、HUD 与结算。
- 离线 glTF 车辆及 PBR 基础材质（支持小米 SU7 `assets/models/XiaomiSU7.glb` 与领克 08 `assets/models/LynkCo08.glb` 双写实车模，均含 `Paint1Mtl` 换色/程序化车衣通道、自发光前灯/贯穿尾灯与 `BLEND` 透明玻璃后绘制；两者不可用时回退 `ToyCar.glb` 与程序化低模；AI 车混排 SU7 与领克 08；65 米内精细模型，远距离切低模）、程序化极夜霓虹城市街头赛道（黄昏入夜天穹与协调雾效、深色城市地面、确定性建筑群与发光窗格/霓虹灯带、交替路灯、霓虹护栏及重塑后的起点龙门架/看台/维修区）。
- 汽车工坊（3D 实时旋转预览 + 全中文改装界面）：主菜单「汽车工坊」入口，支持手势 360° 旋转与自动慢旋；可自由改装车型（小米 SU7 / 领克 08）、12 款车色、6 款着色器程序化车衣（纯色/双色渐变/赛车条纹/碳纤黑/哑光/霓虹描边）、5 款尾翼（无 + 4 款尾翼包配件）、3 款轮毂（原厂/锻造多辐/Work 竞速，换轮毂时隐藏原轮毂面保留原轮胎与刹车盘）× 4 种轮毂配色、霓虹底盘灯（关 + 5 色）、排气火焰色（4 色）与自定义中文/字母数字车牌（256×64 离屏渲染纹理贴合车尾发光牌框）；保存至独立 `SharedPreferences` 键并在比赛中实时生效，返回不保存则还原。
- 氮气蓝青色闪烁尾焰（玩家与 AI 均支持，已按 SU7 车尾扩散器几何对位）、刹车尾灯增亮（按 SU7 贯穿式星环尾灯轮廓对位）与高速边缘速度线（纯视觉，不影响物理）。
- 零依赖在线更新：启动异步静默检查 + 主菜单「检查更新」与当前版本号展示，支持版本对比、进度取消下载、SHA-256 完整性校验、自写只读 `ContentProvider` 唤起系统安装器及 Android 8+「安装未知应用」权限引导。
- 应用图标与菜单视觉素材：已接入多分辨率启动图标（`ic_launcher` / `ic_launcher_round`）、主菜单背景图（`assets/images/menu-bg.jpg`，按屏幕尺寸 `inSampleSize` 采样并叠加深色渐变遮罩）及赛道卡片图（落日山谷 `track-sunset.jpg`、盘山公路 `track-mountain.jpg`，含选中高亮与纯色回退）。

当前虽已接入小米 SU7 外部车模，但六款车共享同一车身网格（无独立车轮转动/转向动画），场景仍为程序化几何而非照片级写实渲染，尚未实现真实阴影或 HDR 反射；本轮小米 SU7 车模接入及此前夜色城市/特效、在线更新、图片素材接入仅在本机完成离线逻辑、GLB 结构/包围盒校验、纯 JVM 单元测试、NDK `clang++` 语法检查与 `javac` 编译检查，尚未执行 Gradle 构建或上真机验证（尤其 SU7 真机画面质感、车头朝向与灯光/尾焰对位、多车近距帧率、图片显示与小屏横屏排版、静态 VBO 赛道切换、在线更新的安装授权流程与跨版本签名一致性尚未在真机实测）。

## 在线更新与发布（dl / Cloudflare R2）

- 清单地址：`https://dl.751152.xyz/neonrush/latest.json`（使用 R2 桶 `duckmusic-apk` 下的独立 `neonrush/` 前缀，与 `updates/` 完全隔离）。
- 清单字段：`version`（字符串，如 `"1.1.0"`）、`versionCode`（正整数）、`downloadUrl`（仅接受 `https://dl.751152.xyz/neonrush/...`）、`description`（中文更新说明）、`forceUpdate`（布尔值）、`sha256`（APK 的 64 位小写十六进制 SHA-256）、`sizeBytes`（正整数）。
- 安全校验：客户端拒绝非 HTTPS、非 `dl.751152.xyz` 域名、非 `/neonrush/` 前缀、含路径穿越或缺失/非法 `sha256` 的清单；重定向同样逐跳校验域名与协议；下载完成比对文件体积与 SHA-256，不一致立即删除且绝不安装；自写 `UpdateApkProvider` 非导出且仅只读暴露单一更新 APK 路径。

发布脚本（不含任何密钥，发布前请先完成带签名的 release APK 构建）：

```sh
# 需预先准备好本地凭据（不提交到仓库）：
#   ~/.config/cloudflare/token    Cloudflare API Token（具备 R2 写入权限）
#   ~/.config/cloudflare/account  Cloudflare Account ID
scripts/publish-dl.sh \
  --apk app/build/outputs/apk/release/app-release.apk \
  --version 1.1.0 \
  --version-code 2 \
  --description "夜色霓虹城市街头上线，新增氮气尾焰与在线更新功能。"
```

脚本会计算 APK 的 SHA-256 与字节数，先上传 `neonrush/NeonRush-v<version>.apk`，再上传 `neonrush/latest.json`，并自动 `curl` 验证两个直链均返回 HTTP 200 且清单字段一致（可选 `--force` 开启强制更新）。

## 构建与签名

需要 JDK 17 或更新的兼容版本、Android SDK 36、NDK 28.2.13676358、CMake 3.22.1。项目目前构建 arm64-v8a APK，当前版本为 `1.1.0`（`versionCode = 2`）。

在项目根目录创建不提交的 `local.properties`：

```properties
sdk.dir=/your/android/sdk
```

Release 签名约定：在项目根目录创建不提交的 `keystore.properties`（已加入 `.gitignore`，切勿提交 keystore 或密码）：

```properties
storeFile=/path/to/your-release.keystore
storePassword=your_store_password
keyAlias=your_key_alias
keyPassword=your_key_password
```

- 存在 `keystore.properties` 时，`:app:assembleRelease` 使用其中配置签名并输出 `app-release.apk`（若缺少字段或 keystore 文件不存在则构建报错中止）。
- 不存在 `keystore.properties` 时，debug 构建不受影响；release 构建会输出明显警告并回退生成未签名的 `app-release-unsigned.apk`（不可直接发布到 dl）。

```sh
./gradlew :app:assembleDebug
./gradlew :app:assembleRelease
./gradlew :app:assembleDebugAndroidTest :app:lintDebug
```

输出：`app/build/outputs/apk/debug/app-debug.apk`、`app/build/outputs/apk/release/app-release.apk`。

## 测试

```sh
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v
c++ -std=c++17 -O2 tests/raceinput_test.cpp -o /tmp/raceinput-test
/tmp/raceinput-test
c++ -std=c++17 -O2 tests/citylayout_test.cpp -o /tmp/citylayout-test
/tmp/citylayout-test

# 在线更新纯 Java 逻辑测试（无需 Android 运行时）
mkdir -p /tmp/neonrush-update-test
~/workspace/tools/android-toolchain/jdk17/bin/javac -d /tmp/neonrush-update-test \
  app/src/main/java/com/neonrush/game/UpdateManifest.java tests/UpdateManifestTest.java
~/workspace/tools/android-toolchain/jdk17/bin/java -cp /tmp/neonrush-update-test UpdateManifestTest

adb install -r app/build/outputs/apk/debug/app-debug.apk
adb install -r app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk
adb shell am instrument -w com.neonrush.game.test/com.neonrush.game.RaceControlInstrumentation
```

历史版本在连接真机环境中执行过 20 项真机场景、Debug 构建与 Lint；本轮在未运行 Gradle 构建及无真机环境下执行了 4 项资源检查（APK 检查跳过）、原生输入边界/并发测试、城市布局安全距离/窗格上限/确定性原生测试及在线更新纯 JVM 单元测试，**尚未重新构建 APK 或进行真机视觉/性能/在线更新安装授权流程验证**。详见 [GAMEPLAY.md](GAMEPLAY.md)。

## 资源与授权

第三方模型和库的来源、许可及限制见 [VEHICLE_ASSETS.md](VEHICLE_ASSETS.md) 和 `app/src/main/assets/THIRD_PARTY_NOTICES.txt`。

- 小米 SU7 车模署名（CC-BY-4.0）：This work is based on "Xiaomi SU7" (https://sketchfab.com/3d-models/xiaomi-su7-ca2cda599f5341068c992c9f44551bf9) by GT Cars: Hyperspeed (https://sketchfab.com/Car2022) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 领克 08 车模署名（CC-BY-4.0）：This work is based on "lynk and co 08" (https://sketchfab.com/3d-models/lynk-and-co-08-9a2877b50c004e66a6650ebbf1fc1afa) by MattDoesBlender (https://sketchfab.com/MattDoesBlender) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 尾翼包配件署名（CC-BY-4.0）：This work is based on "Ultimate Car Spoiler Pack | Game-Ready" (https://sketchfab.com/3d-models/ultimate-car-spoiler-pack-game-ready-61834dfc0ef444e8a41e10477dd5318c) by DevPoly3D (https://sketchfab.com/DevPoly3D) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 锻造多辐轮毂署名（CC-BY-4.0）：This work is based on "Car Wheel / rim" (https://sketchfab.com/3d-models/car-wheel-rim-232904121fff4e558b55ce724df7e47f) by ✮𝖀𝖓𝖋𝖔𝖗𝖌𝖊𝖙𝖙𝖆𝖇𝖑𝖊 𝕹𝖆𝖒𝖊✮ (https://sketchfab.com/austinchasejez23) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- Work Emotion 竞速轮毂署名（CC-BY-4.0）：This work is based on "Racing Wheel - Work Emotion CR-KAI" (https://sketchfab.com/3d-models/racing-wheel-work-emotion-cr-kai-3025fa1677784df99abcf1cd2a30c5fa) by NERO (https://sketchfab.com/gordeykomark) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)

图片素材（`app/src/main/assets/images/menu-bg.jpg`、`track-sunset.jpg`、`track-mountain.jpg` 及 `app/src/main/res/mipmap-*/ic_launcher*.png`）由 mengmaai 生图公益站于 2026-12-22 串行生成并压缩后接入，用于应用图标、主菜单背景与赛道选择卡片（尚未真机验证显示效果）。

本机 SDK 配置、构建产物、密钥及缓存不提交。
