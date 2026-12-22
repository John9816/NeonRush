# 极夜狂飙：操控、中文化与目标方向

## 操作方式

- 左下 `◀` / `▶`：按住转向，松手平滑回正；两侧同时按下时中立。
- 右下 `油门`：按住前进，松开滑行；默认关闭自动油门，不再强制全油门。
- `刹车`：按住减速，优先于油门和氮气。
- `氮气`：按住加速并消耗能量，按钮显示剩余百分比。
- 顶部 `自动油门`：可切换并保存偏好，开启时仍由玩家转向和刹车。
- 顶部 `暂停`：进入暂停菜单。切到后台或失去窗口焦点自动暂停并释放输入。
- 键盘：A/D 或左右方向键转向，W/上方向键油门，S/下方向键/Shift 刹车，空格氮气，P 暂停。

控制层使用真实 Android 按钮，支持独立多点触控、按下反馈、无障碍说明和至少 48dp 的按钮高度。不再用左半屏隐形的绝对位置控制转向。

## 修复的可玩性问题

1. 左右方向与 +Z 追尾镜头实际投影不一致，现已修正玩家输入符号。
2. 转向平滑原来将当前值与自身插值，现改用独立目标值。
3. 玩家与最后一辆对手起跑位置重叠，现统一分配六个不同位置。
4. 强制全油门且踏板只有一个触点，现支持手动油门及多指组合。
5. 暂停、取消、滑出、焦点丢失可能残留输入，现明确释放。
6. UI 与 GL 线程同时修改模拟状态，现同步状态读写；完整操控帧用原子字更新，不锁触控路径。
7. 赛道选择先覆盖索引，导致不重建赛道，现先判断再更新。

## 全中文范围

应用名、比赛模式、赛道、六款原创车辆名与动力介绍、价格/速度单位、车库、HUD、操作说明、暂停、结算、最佳圈速与赛道提示。存档键/代码接口/第三方许可原文不翻译，保持兼容与授权完整。

车辆名为原创中文名，不是《极品飞车》或车厂授权品牌。界面采用碳黑底、冷蓝高亮、清晰踏板，HUD 文字增加深色底板。

## 与《极品飞车》方向的差距

参考方向是写实街头竞速、直接的驾驶操作、追尾镜头、速度感和完整比赛闭环；不复制其商标、车型或专有素材。

本轮已将白天草地赛道程序化升级为「极夜霓虹城市街头」：包含黄昏入夜天穹与协调雾效、深色城市地面、护栏外确定性高层建筑群（深色立面、有亮有灭的暖黄/冷白发光窗格与克制霓虹灯带）、沿路交替路灯、双色霓虹护栏、夜色重塑的起点龙门架/看台/维修区，以及玩家和 AI 的氮气蓝青色闪烁尾焰、刹车尾灯增亮与高速边缘速度线（纯视觉、不改物理）。

本轮已接入小米 SU7（`assets/models/XiaomiSU7.glb`，CC-BY-4.0）与领克 08（`assets/models/LynkCo08.glb`，CC-BY-4.0，经离线去内饰、赋 PBR 材质与 `gltfpack` 减面至 99,184 面）双写实车模，并新增「汽车工坊」：支持 3D 旋转实时预览、选车、12 款车色、6 款程序化车衣、4 款外部尾翼、2 款外部轮毂 × 4 色（干净隐藏原轮毂面、保留轮胎与刹车）、霓虹底盘灯、4 色排气火焰及自定义中文/字母数字 3D 发光车牌，保存至独立存档键并在比赛中生效（AI 对手混排 SU7 与领克 08，延续 65 米 LOD 策略）。

当前仍是原型，不是同等级产品：替换轮毂支持滚动旋转，但原厂车轮暂无独立转向骨架；城市建筑与街道均为程序化几何，非照片级渲染；仍缺少真实阴影与 HDR 环境反射。

- 小米 SU7 车模署名（CC-BY-4.0）：This work is based on "Xiaomi SU7" (https://sketchfab.com/3d-models/xiaomi-su7-ca2cda599f5341068c992c9f44551bf9) by GT Cars: Hyperspeed (https://sketchfab.com/Car2022) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 领克 08 车模署名（CC-BY-4.0）：This work is based on "lynk and co 08" (https://sketchfab.com/3d-models/lynk-and-co-08-9a2877b50c004e66a6650ebbf1fc1afa) by MattDoesBlender (https://sketchfab.com/MattDoesBlender) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 尾翼包配件署名（CC-BY-4.0）：This work is based on "Ultimate Car Spoiler Pack | Game-Ready" (https://sketchfab.com/3d-models/ultimate-car-spoiler-pack-game-ready-61834dfc0ef444e8a41e10477dd5318c) by DevPoly3D (https://sketchfab.com/DevPoly3D) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 锻造多辐轮毂署名（CC-BY-4.0）：This work is based on "Car Wheel / rim" (https://sketchfab.com/3d-models/car-wheel-rim-232904121fff4e558b55ce724df7e47f) by ✮𝖀𝖓𝖋𝖔𝖗𝖌𝖊𝖙𝖙𝖆𝖇𝖑𝖊 𝕹𝖆𝖒𝖊✮ (https://sketchfab.com/austinchasejez23) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- Work Emotion 竞速轮毂署名（CC-BY-4.0）：This work is based on "Racing Wheel - Work Emotion CR-KAI" (https://sketchfab.com/3d-models/racing-wheel-work-emotion-cr-kai-3025fa1677784df99abcf1cd2a30c5fa) by NERO (https://sketchfab.com/gordeykomark) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)

## 回归检查

```sh
gradle :app:assembleDebug :app:assembleDebugAndroidTest :app:lintDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb install -r app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk
adb shell am instrument -w com.neonrush.game.test/com.neonrush.game.RaceControlInstrumentation
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v
c++ -std=c++17 -O2 tests/raceinput_test.cpp -o /tmp/raceinput-test && /tmp/raceinput-test
c++ -std=c++17 -O2 tests/citylayout_test.cpp -o /tmp/citylayout-test && /tmp/citylayout-test
```

设备测试使用系统注入的单指/双指操作，检查原生输入和实际车头变化，而非只检查按钮高亮。设备厂商限制系统注入 `ACTION_CANCEL`，该项通过应用窗口分发测试并结束系统手势；其余触控仍走系统输入。测试保存并恢复用户偏好。

资源测试继续核验 GLB、许可、材质与 APK 一致性；原生测试包含 2001 组输入往返、非法值/边界、刹车优先、20 万次原子并发更新，以及城市布局最小赛道距离、紧发夹弯零侵入、窗格上限和确定性测试。

## 本轮已执行的验证

- 夜色霓虹城市街头 + 氮气尾焰/刹车增亮/高速速度线 + dl 在线更新 + 图片素材接入（应用图标、主菜单背景、赛道卡片）与代码审查修复，在本机离线执行了：
  - `tests/test_vehicle_asset.py`：4 项模型/结构/材质/许可测试通过，1 项 APK 内容校验因未构建 APK 而跳过。
  - `tests/raceinput_test.cpp`：2001 组原生输入往返与 20 万次并发更新测试通过。
  - `tests/citylayout_test.cpp`：双赛道与紧发夹弯安全距离、排斥区、防重叠、窗格上限、交替路灯及确定性测试全部通过。
  - `tests/UpdateManifestTest.java`（JDK 17 纯 JVM 测试）：覆盖新版/同版/旧版比较、完整中文清单解析与额外字段兼容、各必填字段缺失/类型错误拦截、非法协议/域名/前缀/路径穿越 URL 拦截、64 位小写 SHA-256 校验及 `UpdateApkProvider` 路径防穿越校验。
  - `javac`（JDK 17 + `android-36/android.jar`）全量 Java 源码编译检查通过。
- 图片素材来源与接入：应用图标（`mipmap-*/ic_launcher.png`、`ic_launcher_round.png`）、主菜单背景（`assets/images/menu-bg.jpg`）及赛道选择卡片（`assets/images/track-sunset.jpg`、`assets/images/track-mountain.jpg`）由 mengmaai 生图公益站于 2026-12-22 串行生成；主菜单与赛道卡片均采用 `BitmapFactory.Options` `inSampleSize` + `RGB_565` 采样加载并在销毁时回收，图片加载失败自动回退纯色/文字样式。
- 在线更新约定：清单固定走 `https://dl.751152.xyz/neonrush/latest.json`（与 `updates/` 前缀隔离），强制更新（`forceUpdate=true`）时不提供「稍后」按钮并阻止进入/重启比赛；发布使用 `scripts/publish-dl.sh`，release 签名通过不提交的 `keystore.properties` 读取。
- 本轮**未执行** Android Gradle 构建、APK 打包、Android Lint、GLES 2.0 驱动实机着色器编译、真机视觉/亮度/菜单背景与赛道卡片排版（含 640x360dp 小屏横屏）检查、低端机帧率实测，以及**真机上的在线更新下载、Android 8+「安装未知应用」授权跳转返回继续安装、与跨版本覆盖安装签名一致性验证**（既有 20 项真机场景与 Debug/Lint 记录来自此前版本，需在构建并上真机后完整回归）。
