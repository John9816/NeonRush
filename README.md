# 极夜狂飙（NeonRush）

Android 原生赛车原型：Java 全中文界面与多点触控，C++17 / OpenGL ES 2.0 赛车模拟和渲染。

## 当前功能

- 计时挑战、六车街头竞速与淘汰挑战。
- 左右转向、手动油门、刹车、**漂移**、**氮气大喷**及可切换自动油门；支持比赛中一键静音/开启音效。
- **QQ 飞车式漂移与小喷**：按住「漂移」（或键盘空格 / Shift）+ 转向进入漂移，触发车身横摆角、后轮烟雾粒子、地面胎痕与漂移集气视觉提示；漂移期间速度略降但过弯半径更小，按漂移角度与持续时长快速攒氮气，松开漂移触发短时小喷加速。
- **氮气系统改造**：大幅降低自动回复，改以漂移集气为核心；满槽点击氮气释放锁存式「超级大喷」（强加速 + FOV 拉伸 + 加大双层火焰 + 高密速度线），半槽亦可按住喷射；AI 对手同样会在弯道集气并在弯后直道概率释放氮气。
- **赛道加速带与检查点**：落日山谷/盘山公路各布置 5 处、霓虹竞技场布置 6 处程序化发光箭头加速带，玩家与 AI 压过均触发短时冲刺加速与特效；三条赛道均启用有序 4 扇区检查点（Q1→Q2→Q3→终点）防跳圈校验。
- **全面翻新 HUD**：左上实时排名/圈数卡片与闭合赛道小地图（含 AI 彩点与高亮玩家方向标）、右上圈速/最佳圈速卡片、右下圆形速度表（表盘刻度 + 指针 + 数字 km/h + 挡位）与贴合外圈的弧形氮气槽、开赛 3-2-1-GO 动态大字倒计时（倒计时期间锁定起步并支持预踩油门拉转速）。
- **画面提亮与场景增强**：整体提亮并提升霓虹夜色饱和度；新增弯道外侧发光箭头提示牌、无品牌中文霓虹广告牌（「极速」「弯道」「漂移」「狂飙」）、车底柔和半透明椭圆阴影及撞墙/碰车火花粒子（固定容量对象池、零每帧堆分配）。
- **程序合成音效**：基于 `AudioTrack` 实时生成 16-bit PCM（无外部音频文件），包含随转速/动力类型变化的引擎声（含倒计时预踩油门）、风噪、漂移轮胎摩擦声、氮气大喷/漂移小喷/加速带声、倒计时滴声与 GO 和弦及撞墙声，默认开启并支持主菜单与比赛内随时开关。
- 暂停、后台恢复、键盘组合操作；全中文菜单、车辆资料、HUD 与结算。
- **三台写实车模进工坊 & 四轮滚动**：在小米 SU7、领克 08 基础上新增第三台超跑 **「法拉利 458」**（CC-BY-4.0 作者 uliana）；工坊预览按需懒加载高模（`Ferrari458-preview.glb`，302,728 面，含完整内饰与 V8 发动机），比赛使用轻量 LOD（`Ferrari458-race.glb`，93,780 面，去内饰并同时采用加深玻璃 alpha ≥ 0.78 + 暗色座舱内壳 `CabinShellMtl` 防透空）；AI 对手池混排 SU7 / 领克 08 / 法拉利 458；三车均经 `scripts/` 离线脚本切分 4 个独立滚动轮节点（卡钳固定），尾翼/轮毂/底盘灯/尾焰/车牌全适配。
- **渲染与光照升级（GLES 2.0 可行方案）**：新增解析式霓虹城市/天空环境反射（借鉴 MIT 授权 `kart-royale` 的地平线明暗分界 `horizon terminator` 与清漆保色度反射 `chroma-preserving lacquer` 思路），强化双层车漆清漆高光并采用 ACES Filmic 色调映射，支持按画质档缩放反射开销。
- **工坊车辆交互**：支持开/关车门、开/关前引擎盖（法拉利为前备箱）、开/关后备箱（法拉利为后置 V8 透明玻璃引擎舱盖）、车灯开关（大灯发光 + 地面光斑/光束）、单指 360° 旋转与双指捏合缩放/按钮缩放；开合状态仅预览不存档，全部交互按钮 ≥48dp 且不遮挡底栏。
- **产品级打磨与新赛道**：统一明亮高饱和霓虹卡通视觉语言；新增界面淡入过渡、按钮弹性按压反馈、结算页名次动画与三星评级、带进度条与中文提示的加载页、首次进比赛可跳过的新手引导、持久化设置页（画质三档流畅/均衡/高清、音效与程序合成 Synthwave BGM 独立开关与音量、按键大小与左右手布局、帧率显示、低帧率自动建议降档提示）及后台/来电/锁屏恢复与 GL 异常兜底；基于 **Kenney Racing Kit（CC0）** 10 个精选 3D 赛道道具新增第三条赛道 **「霓虹竞技场」**（含 6 处加速带、专属赛道预览卡片 `track-circuit.jpg`、完整 AI 路线与检查点）。
- **1.2.1 汽车工坊写实展厅升级**：重塑独立封闭式深色豪华展厅与抛光地面平面镜像倒影、圆形深色转盘及按三车轮位生成的羽化车底接触阴影。
- **1.2.2 沉浸式实景入场 + 极夜改装店 + 车模细节精细化**：
  - **沉浸式 3D 实景主菜单与无黑屏转场**：均衡/高清档主菜单不再使用静态背景图遮挡，改为直接展示玩家当前改装车辆于 3D 改装店中的实景缓慢环绕画面（支持主菜单直接手指拖动观赏），顶部/底部采用半透明悬浮玻璃栏（保留全部中文入口与触控安全区）；流畅档自动回退为静态背景图并保留平滑过渡；启动加载页等待首帧渲染完成后平滑淡出，点「开始比赛」触发镜头推进拉升转场进入赛道，点「汽车工坊」在统一场景中无黑屏平滑滑动进入改装店；程序合成 Synthwave BGM 按主菜单/改装店/比赛三场景动态切换滤波器与律动氛围。
  - **360°「极夜改装」改装店铺场景**：在保留抛光地面倒影、发光转盘与青色灯带的基础上，单静态 VBO 合并程序化低模改装店元素——双柱液压举升机立柱与横梁、红色滚轮工具柜与带扳手剪影的工具墙/工作台、左墙双层 6 只立体轮毂展示架、角落多层轮胎堆、右墙尾翼/排气/油漆罐配件货架、后墙 3D 霓虹灯管招牌「极夜改装」（同步镜像倒映地面）、便携三脚架工作灯、地面工业安全标线与油渍/胶痕质感、无品牌抽象赛车几何海报框、前墙卷帘车库门与防撞柱、顶棚镀锌通风管道与工业吊扇；切换 7 大配件分类时镜头自动平滑聚焦对应部位（轮毂低位特写、尾翼/车牌后部特写、车色/车衣全景）；换件即时触发车身避震回弹动画、配件缩放弹出、全息能量闪光环及机械/喷漆/保存程序音效。
  - **车灯/车身/轮胎轮毂精细化与采样升级**：`proctex.h` 为三台车程序化生成专属 256×256 灯腔贴图（基础色+自发光+法线），小米 SU7（水滴矩阵大灯+星环尾灯）、领克 08（分体「破晓之光」日行灯+下部透镜+盈能晶体尾灯）、法拉利 458（10 珠上扬 LED+双氙气透镜+双圆炮筒 24 珠尾灯）各自贴合灯型并重算精准 UV；开灯点亮灯珠叠加面向相机的柔光 billboard 光晕（工坊与比赛均生效），关灯时自发光归零、熏黑灯腔与金属反射环清晰可见不发白；车体着色器新增跟随车门/前盖/后舱开合的钣金缝隙暗线与倒角法线、门把手、充电口/油箱盖轮廓、分车型格栅网纹（SU7 下蜂窝、领克 08 直瀑格栅、法拉利菱形进气网）与法线扰动、侧裙/保险杠黑色饰件分色、窗框镀铬亮条及后视镜高反光镜面；程序化生成 512×512 胎纹+胎壁字样感贴图、256×256 金属拉丝轮毂+中心盖+5 螺栓孔贴图（原厂与两款改装轮毂均适配）及 256×256 打孔划线刹车盘+高性能红色卡钳；贴图上限升至 2048px 并对 ≤256px 小贴图做 2× Catmull-Rom 锐化放大，支持扩展可用时开启各向异性过滤（流畅 1x / 均衡 4x / 高清 8x）。
  - **GLES 2.0 抗锯齿（FBO FXAA 后处理）**：在 `glrender.h` 实现带自动回退（FBO 不完整或不支持时安全回退直出，支持 `GL_OES_depth24` 时自动升 24-bit 深度）的 FXAA 后处理通道，按画质档实时切换（流畅关 / 均衡标准 FXAA / 高清高质量 FXAA+微锐化），Android HUD 与原生提示文字在抗锯齿解析后绘制，清晰度完全不受影响。
- **1.2.3 左右分屏实景首页 + 全车外观精致化 + 特斯拉 Model 3 / Model Y 完整接入**：
  - **首页左右分屏实景布局**：主菜单重构为顶部标题栏（品牌、当前版本、最佳圈速及声音/设置/检查更新按钮）、左侧约 60% 近景实景展车区（`MENU_DIST = 5.45m`、`FOV = 40°`、`proj.m[8] = 0.34` 离轴构图将车辆精准置于左侧 60% 展区，支持单指 360° 拖动观赏与左下展车徽标，水平渐变遮罩仅柔化右侧菜单底衬，左侧车辆零遮挡）与右侧约 40% 竖排半透明玻璃菜单（比赛模式、赛道卡片、性能座驾、开始比赛与汽车工坊按钮，横屏紧凑/标准全适配且全部交互按钮 ≥48dp，平滑保留开赛推镜与工坊无缝滑镜转场）。
  - **全车外观精致化与首页近景画质提升**：升级车漆金属随角异色（basecoat flop）与双层清漆（宽柔反光+锐利镜面清漆叠加）、玻璃高光闪烁与菲涅尔透射、镜面镀铬与哑光黑饰件对比分离、拉丝轮毂中心桶部遮蔽与打孔刹车盘/烤漆卡钳质感、灯罩聚碳酸酯菲涅尔反光及按各车轮距/胎径定制的三层羽化车底与轮胎接触阴影（比赛车辆同步升级双层羽化地面阴影）；首页/工坊单车近景在均衡与高清档统一启用高质量 FXAA+微锐化抗锯齿并提升展厅反射品质。
  - **特斯拉 Model 3 & Model Y 完整接入（工坊五车可选）**：新增 **特斯拉 Model 3**（`TeslaModel3.glb`，1.98 MB / 92,077 面，CC-BY-4.0 作者 `wintrez`）与 **特斯拉 Model Y**（`TeslaModelY.glb`，1.90 MB / 90,917 面，CC-BY-4.0 作者 `tonielpro520`），经 `scripts/process_tesla.py` 离线统一 `Paint1Mtl` 车漆、分离 12–13 套 PBR 材质、切分 11 个独立交互/滚动节点（车身、四滚动轮且卡钳固定、四车门、前备箱、Model 3 后备箱 / Model Y 掀背尾门并附暗色内衬防露洞）；支持 12 款车漆/6 款车衣实时换色、专属矩阵 LED 大灯与 C 形 LED 尾灯程序化贴图与法线、全套尾翼/轮毂/底盘灯/尾焰/3D 车牌挂点（车牌随 Model 3/Y 尾门联动开合）、5 车 AI 对手池混排与首页实景展示，并完全兼容旧版 `ws_*` 存档。
- 零依赖在线更新：启动异步静默检查 + 主菜单「检查更新」与当前版本号展示，支持版本对比、进度取消下载、SHA-256 完整性校验、自写只读 `ContentProvider` 唤起系统安装器及 Android 8+「安装未知应用」权限引导。
- 应用图标与菜单视觉素材：已接入多分辨率启动图标（`ic_launcher` / `ic_launcher_round`）、主菜单背景图（`assets/images/menu-bg.jpg`，供流畅档静态菜单使用）及三条赛道卡片图（落日山谷 `track-sunset.jpg`、盘山公路 `track-mountain.jpg`、霓虹竞技场 `track-circuit.jpg`）。

当前 1.2.3 改动仅在本机完成离线单元测试（22 项 Python 资源与五车切割节点/CC-BY 署名校验、4 组 C++ 单元测试——含 `proctex.h` 五车专属灯腔/胎纹/拉丝轮毂/打孔刹车盘/2× 锐化放大测试、360° 改装店静态几何与五车接触阴影测试、左侧 60% 首页离轴构图常量与旧存档兼容测试、86 项 JVM 更新清单测试）、JDK 17 全量 Java 编译（含 `androidTest`）及 NDK arm64-v8a 编译链接校验，**尚未构建 APK、尚未发布或上真机实测**（左右分屏实景首页在不同横屏分辨率下的排版观感、全车近景漆面/玻璃/灯腔/阴影表现、特斯拉 Model 3/Y 门盖开合与挂点贴合度及真机帧率需真机实测）。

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

需要 JDK 17 或更新的兼容版本、Android SDK 36、NDK 28.2.13676358、CMake 3.22.1。项目目前构建 arm64-v8a APK，当前版本为 `1.2.3`（`versionCode = 6`）。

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
c++ -std=c++17 -O2 tests/raceinput_test.cpp -o /tmp/raceinput-test && /tmp/raceinput-test
c++ -std=c++17 -O2 tests/citylayout_test.cpp -o /tmp/citylayout-test && /tmp/citylayout-test
c++ -std=c++17 -O2 tests/carcustom_test.cpp -o /tmp/carcustom-test && /tmp/carcustom-test
c++ -std=c++17 -O2 tests/racemechanics_test.cpp -o /tmp/racemechanics-test && /tmp/racemechanics-test

# 在线更新纯 Java 逻辑测试（无需 Android 运行时）
mkdir -p /tmp/neonrush-update-test
~/workspace/tools/android-toolchain/jdk17/bin/javac -encoding UTF-8 -d /tmp/neonrush-update-test \
  app/src/main/java/com/neonrush/game/UpdateManifest.java tests/UpdateManifestTest.java
~/workspace/tools/android-toolchain/jdk17/bin/java -cp /tmp/neonrush-update-test UpdateManifestTest

adb install -r app/build/outputs/apk/debug/app-debug.apk
adb install -r app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk
adb shell am instrument -w com.neonrush.game.test/com.neonrush.game.RaceControlInstrumentation
```

本轮 1.2.3 已在本机离线跑通全部 Python 资源测试（含特斯拉 Model 3 / Model Y 资产与署名测试）、4 组 C++ 单元测试（含五车专属灯腔/轮胎/轮毂/刹车盘贴图、360° 改装店静态几何与镜像倒影、左右分屏离轴构图与旧存档兼容测试）、`UpdateManifestTest` 纯 JVM 测试、`javac` 全量 Java 编译及 NDK arm64-v8a 编译链接；**尚未构建 APK 或进行真机实测**。详见 [GAMEPLAY.md](GAMEPLAY.md)。

## 资源与授权

第三方模型和库的来源、许可及限制见 [VEHICLE_ASSETS.md](VEHICLE_ASSETS.md) 和 `app/src/main/assets/THIRD_PARTY_NOTICES.txt`。

- 小米 SU7 车模署名（CC-BY-4.0）：This work is based on "Xiaomi SU7" (https://sketchfab.com/3d-models/xiaomi-su7-ca2cda599f5341068c992c9f44551bf9) by GT Cars: Hyperspeed (https://sketchfab.com/Car2022) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 领克 08 车模署名（CC-BY-4.0）：This work is based on "lynk and co 08" (https://sketchfab.com/3d-models/lynk-and-co-08-9a2877b50c004e66a6650ebbf1fc1afa) by MattDoesBlender (https://sketchfab.com/MattDoesBlender) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 法拉利 458 车模署名（CC-BY-4.0）：This work is based on "Ferrari 458 Italia | Detailed PBR Car Model" (https://sketchfab.com/3d-models/ferrari-458-italia-detailed-pbr-car-model-635c66af95794db0bf956e15f2eba29e) by uliana (https://sketchfab.com/uliana-) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 特斯拉 Model 3 车模署名（CC-BY-4.0）：This work is based on "Tesla M3 model" (https://sketchfab.com/3d-models/tesla-m3-model-3a602469d7874d1397efa67182198705) by wintrez (https://sketchfab.com/wintrez) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 特斯拉 Model Y 车模署名（CC-BY-4.0）：This work is based on "2021 Tesla Model Y" (https://sketchfab.com/3d-models/2021-tesla-model-y-59e2ead369984b1a85c800ff6cf6789d) by tonielpro520 (https://sketchfab.com/tonielpro520) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- Kenney Racing Kit 赛道道具署名（CC0 1.0）："Racing Kit" by Kenney (https://kenney.nl/assets/racing-kit), CC0 1.0 Universal (https://creativecommons.org/publicdomain/zero/1.0/)
- 程序化环境反射/清漆层着色器思路参考（MIT）：kart-royale, Copyright (c) 2026 Ryan Campbell, MIT License（完整声明见 `THIRD_PARTY_NOTICES.txt`）
- 尾翼包配件署名（CC-BY-4.0）：This work is based on "Ultimate Car Spoiler Pack | Game-Ready" (https://sketchfab.com/3d-models/ultimate-car-spoiler-pack-game-ready-61834dfc0ef444e8a41e10477dd5318c) by DevPoly3D (https://sketchfab.com/DevPoly3D) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 锻造多辐轮毂署名（CC-BY-4.0）：This work is based on "Car Wheel / rim" (https://sketchfab.com/3d-models/car-wheel-rim-232904121fff4e558b55ce724df7e47f) by ✮𝖀𝖓𝖋𝖔𝖗𝖌𝖊𝖙𝖙𝖆𝖇𝖑𝖊 𝕹𝖆𝖒𝖊✮ (https://sketchfab.com/austinchasejez23) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- Work Emotion 竞速轮毂署名（CC-BY-4.0）：This work is based on "Racing Wheel - Work Emotion CR-KAI" (https://sketchfab.com/3d-models/racing-wheel-work-emotion-cr-kai-3025fa1677784df99abcf1cd2a30c5fa) by NERO (https://sketchfab.com/gordeykomark) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)

图片素材（`app/src/main/assets/images/menu-bg.jpg`、`track-sunset.jpg`、`track-mountain.jpg` 及 `app/src/main/res/mipmap-*/ic_launcher*.png`）由 mengmaai 生图公益站于 2026-12-22 串行生成并压缩后接入，用于应用图标、主菜单背景与赛道选择卡片（尚未真机验证显示效果）。

本机 SDK 配置、构建产物、密钥及缓存不提交。
