# 极夜狂飙：操控、中文化与目标方向

## 操作方式

- 左下 `◀` / `▶`：按住转向，松手平滑回正；两侧同时按下时中立。
- 右下 `油门`：按住前进，松开滑行；倒计时期间可预踩油门拉升转速；默认关闭自动油门。
- `刹车`：按住减速，优先于油门、漂移和氮气。
- `漂移`（刹车键正上方）：按住漂移 + 转向进入漂移，车身产生横摆角、后轮冒烟并留下地面胎痕，速度略降但过弯半径变小，按漂移时长与角度快速积攒氮气；持续漂移 ≥ 0.45 秒后松开自动触发「漂移小喷」短时加速。
- `氮气`（油门键正上方）：半槽以上可按住喷射；满槽（≥ 94%）点击释放锁存式「超级大喷」（强加速 + FOV 拉伸 + 加大尾焰 + 高密速度线）。
- 顶部 `暂停` / `自动油门` / `声音`：可切换自动油门与静音（与主菜单音效设置同步保存）；切到后台或失去窗口焦点自动暂停并释放全部输入。
- 键盘：A/D 或左右方向键转向，W/上方向键油门，S/下方向键刹车，空格/左右 Shift 漂移，E/N/X/Ctrl 氮气，P 暂停。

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
- 法拉利 458 车模署名（CC-BY-4.0）：This work is based on "Ferrari 458 Italia | Detailed PBR Car Model" (https://sketchfab.com/3d-models/ferrari-458-italia-detailed-pbr-car-model-635c66af95794db0bf956e15f2eba29e) by uliana (https://sketchfab.com/uliana-) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 特斯拉 Model 3 车模署名（CC-BY-4.0）：This work is based on "Tesla M3 model" (https://sketchfab.com/3d-models/tesla-m3-model-3a602469d7874d1397efa67182198705) by wintrez (https://sketchfab.com/wintrez) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 特斯拉 Model Y 车模署名（CC-BY-4.0）：This work is based on "2021 Tesla Model Y" (https://sketchfab.com/3d-models/2021-tesla-model-y-59e2ead369984b1a85c800ff6cf6789d) by tonielpro520 (https://sketchfab.com/tonielpro520) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- Kenney Racing Kit 赛道道具署名（CC0 1.0）："Racing Kit" by Kenney (https://kenney.nl/assets/racing-kit), CC0 1.0 Universal
- 环境反射/清漆着色与操控手感/镜头/漂移容错参考（MIT）：kart-royale, Copyright (c) 2026 Ryan Campbell, MIT License
- 尾翼包配件署名（CC-BY-4.0）：This work is based on "Ultimate Car Spoiler Pack | Game-Ready" (https://sketchfab.com/3d-models/ultimate-car-spoiler-pack-game-ready-61834dfc0ef444e8a41e10477dd5318c) by DevPoly3D (https://sketchfab.com/DevPoly3D) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 锻造多辐轮毂署名（CC-BY-4.0）：This work is based on "Car Wheel / rim" (https://sketchfab.com/3d-models/car-wheel-rim-232904121fff4e558b55ce724df7e47f) by ✮𝖀𝖓𝖋𝖔𝖗𝖌𝖊𝖙𝖙𝖆𝖇𝖑𝖊 𝕹𝖆𝖒𝖊✮ (https://sketchfab.com/austinchasejez23) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- Work Emotion 竞速轮毂署名（CC-BY-4.0）：This work is based on "Racing Wheel - Work Emotion CR-KAI" (https://sketchfab.com/3d-models/racing-wheel-work-emotion-cr-kai-3025fa1677784df99abcf1cd2a30c5fa) by NERO (https://sketchfab.com/gordeykomark) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)

## 1.2.0 核心手感、HUD 与表现升级（QQ 飞车方向）

1. **漂移与小喷**：`racemechanics.h` 抽离纯逻辑状态机，支持速度/转向门槛入漂、反打微调漂移角度、更小过弯半径、轻度降速、按角度与时长倍增集气、松漂触发 0.65–1.10 秒小喷；配合车身横摆角、后轮漂移烟雾对象池（192 槽）、地面胎痕环缓冲（96 槽）、后轮霓虹集气光带与 HUD「漂移集气」条。
2. **氮气改造与 AI 氮气**：被动自动回复降至原来的 12%，改为以漂移集气为主；满槽触发锁存超级大喷（强加速、+13° FOV 拉伸、1.5 倍火焰、26 条青色速度线），半槽亦可按住喷射；AI 在急弯模拟漂移集气并于弯后直道按概率触发氮气。
3. **赛道加速带**：双赛道弯后直道各确定性布置 5 处发光箭头加速带，静态底座 + 每帧滚动发光箭头；玩家与 AI 压过均触发 1.25 秒冲刺加速、能量微补及特效。
4. **HUD 全面升级**：左上实时排名/圈数卡片与闭合霓虹小地图（含玩家高亮方向标与 AI 彩点）；右上本圈/最佳/上圈/总计圈速与车型信息；右下圆形速度表（270° 刻度、红区、发光指针、数字 km/h、挡位）与贴合外圈的弧形氮气槽；开赛 3-2-1-GO 动态缩放 + 进度环演出。
5. **画面提亮与场景增强**：提升夜景光照与饱和度（世界着色器与 PBR 车体着色器均做亮度与色彩提振）；新增弯道外侧发光箭头提示牌、无品牌中文霓虹广告牌（「极速」「弯道」「漂移」「狂飙」）、贴地柔和双层椭圆车底阴影与撞墙/碰车火花粒子。
6. **程序合成音效**：`AudioEngine.java` 基于 `AudioTrack` 实时合成引擎声（含倒计时预踩油门）、风噪、漂移轮胎摩擦声、氮气大喷、漂移小喷、加速带合成扫频、倒计时 3-2-1 滴声与 GO 双音和弦及撞墙声，默认开启并支持主菜单/赛内静音。

7. **法拉利 458、环境反射与工坊交互**：法拉利 458 接入为工坊第三台车（预览高模 302k 面 / 比赛 LOD 93k 面，比赛版加深玻璃并内置暗色座舱壳防透空），AI 池混排三车；三台车均切分四轮滚动节点与门/前盖/后舱铰链枢轴（脚本在 `scripts/process_ferrari458.py`、`scripts/process_lynkco08.py`、`scripts/process_su7.py`），工坊支持车门/引擎盖/后备箱开合动画、车灯开关（发光+地面光斑）与双指/按钮缩放；GLES 2.0 车体着色器新增解析式霓虹环境反射与双层清漆高光（参考 MIT `kart-royale`）。
8. **产品级打磨与 Kenney 赛道 3**：统一高饱和霓虹视觉体系，新增设置页（流畅/均衡/高清画质分级、音效与程序合成 Synthwave BGM 音量、按键大小/左右手布局、帧率显示）、加载页、首次进赛可跳过的新手引导、结算三星评级动画、低帧率降档建议及 Kenney Racing Kit（CC0）第三条赛道「霓虹竞技场」。

## 1.2.1 汽车工坊写实展厅复刻

1. **程序化深色豪华展厅**：`workshop.h` 与 `glrender.h` 新增独立展厅静态 VBO 与逐像素展厅着色器（不触碰赛道与比赛渲染），构建封闭深色板墙、折角双层青色霓虹灯带与左侧竖向青色光柱、立柱光缝、右侧玻璃分隔微暖陈列龛、天花板线性 LED 灯管及轨道射灯；流畅档自动简化建筑细节。
2. **抛光地面平面镜像倒影（GLES 2.0 零模板缓冲方案）**：Pass 1 以 `Y = FLOOR_Y` 镜像矩阵绘制展厅灯带/立柱/转盘青色发光环、完整车模（含开合车门/前盖/后舱盖、尾翼、自定义轮毂、3D 车牌、底盘灯、大灯与尾焰）并保持法线/视线/切线手性与垂直距离衰减一致；清空深度后在 Pass 2 以菲涅尔半透明深色抛光混凝土地面叠加混合，实现自然渐隐的抛光地面倒影。画质分级控制：流畅档关闭平面倒影 pass；均衡档开启倒影（面板闭合时法拉利倒影采用轻量 LOD）；高清档完整开启高模倒影。
3. **圆形深色转盘与轮胎接触阴影**：64 边（流畅档 36 边）深色拉丝金属转盘配同心缝线与青色 LED 环边；根据三台车（小米 SU7 / 领克 08 / 法拉利 458）各自实测轮位动态生成羽化车底 AO 与四轮独立深色接触阴影（留出 16-bit 深度安全偏移防闪烁）。
4. **工坊多聚光灯光照与材质校准**：在 `carasset.cpp` 增加工坊专属展厅模式（比赛光照完全不变），模拟顶部平行线性灯管在车顶/引擎盖/腰线拉出细长高光线、双顶聚光灯 + 青色墙面补光 + 微暖侧补光，强化双层清漆层、加深熏黑玻璃反光，并校准 SU7 原厂轮毂金属度与三车轮胎硫化橡胶哑光质感；保留 ACES Filmic 色调映射防过曝。
5. **机位与 UI 协调**：默认改为略低机位前 3/4 视角（车体与地面倒影完整落于顶栏与底栏之间），深色玻璃感顶栏/底栏与展厅氛围统一，360° 旋转、双指/按钮缩放与车门/前盖/后备箱/车灯交互全部保留。

## 回归检查

```sh
gradle :app:assembleDebug :app:assembleDebugAndroidTest :app:lintDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb install -r app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk
adb shell am instrument -w com.neonrush.game.test/com.neonrush.game.RaceControlInstrumentation
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v
c++ -std=c++17 -O2 tests/raceinput_test.cpp -o /tmp/raceinput-test && /tmp/raceinput-test
c++ -std=c++17 -O2 tests/citylayout_test.cpp -o /tmp/citylayout-test && /tmp/citylayout-test
c++ -std=c++17 -O2 tests/carcustom_test.cpp -o /tmp/carcustom-test && /tmp/carcustom-test
c++ -std=c++17 -O2 tests/racemechanics_test.cpp -o /tmp/racemechanics-test && /tmp/racemechanics-test
```

设备测试使用系统注入的单指/双指操作，检查原生输入和实际车头变化，而非只检查按钮高亮。设备厂商限制系统注入 `ACTION_CANCEL`，该项通过应用窗口分发测试并结束系统手势；其余触控仍走系统输入。测试保存并恢复用户偏好。

资源测试继续核验 GLB、许可、材质与 APK 一致性；原生测试包含 2001 组输入往返、漂移位与刹车优先、非法值/边界、20 万次原子并发更新、城市布局安全距离/窗格上限/确定性、汽车工坊挂点/配色校验，以及漂移集气/小喷、双赛道加速带布局与触发、实时排名与 AI 氮气逻辑测试。

## 1.2.2 沉浸式实景入场、极夜改装店与车模精细化

1. **沉浸式 3D 实景主菜单与平滑转场**：均衡/高清档主菜单实时渲染玩家当前改装车辆于 360° 改装店内的缓慢环绕镜头（并支持主菜单直接单指拖动观赏），顶部与底部以半透明悬浮栏承载全部中文入口，中央视野完全留给车辆；流畅档可降回静态图背景并保留淡入淡出转场。启动加载页等待首帧渲染完成后平滑淡出；点击「开始比赛」触发相机推进与视野拉伸转场无缝衔接开赛；点击「汽车工坊」镜头在同场景中平滑移动进入改装店，全程无黑屏跳变。`AudioEngine` 按主菜单/改装店/比赛三场景动态切换 BGM 滤波与节奏氛围。
2. **360°「极夜改装」改装店铺**：保留抛光地面平面倒影、圆形拉丝转盘与青色发光环，在单静态 VBO 内合并程序化低模改装店元素——双柱液压举升机与横梁、红色滚轮工具柜/工作台/工具墙、左墙双层 6 只 3D 轮毂展示架、多处轮胎堆、右墙尾翼/排气/漆罐货架、后墙 3D 霓虹招牌「极夜改装」（带地面倒影）、便携三脚架工作灯、工业地面安全标线与油渍/伸缩缝质感、无品牌抽象赛车海报框、前墙卷帘车库门与防撞柱、顶棚镀锌通风管道与工业吊扇。切换 7 大改装分类时相机自动平滑聚焦对应部位（轮毂特写、尾翼/车牌特写、车漆全景等），每次换件触发避震回弹动画、配件弹出缩放、全息能量闪光环与程序化机械/喷漆/保存音效。
3. **车灯/车身/轮胎轮毂精细化**：新增零依赖 `proctex.h` 生成高分辨率程序化贴图与法线——小米 SU7 水滴矩阵大灯与星环尾灯、领克 08 分体破晓之光日行灯与盈能晶体尾灯、法拉利 458 十珠 LED/双氙气大灯与双圆炮筒 24 珠尾灯均重算贴合 UV；开灯点亮灯珠并叠加相机朝向柔光 billboard 光晕（工坊与比赛共用），关灯归零自发光并保留清晰熏黑灯腔不发白。车体着色器在 `vLocal` 空间绘制跟随门/盖开合的钣金缝隙暗线与倒角法线、门把手、充电口/油箱盖轮廓、分车格栅网纹（SU7 蜂窝/领克直瀑/法拉利菱形进气网）与法线扰动、侧裙/保险杠分色、窗框镀铬条及后视镜镜面反射。轮胎/轮毂/刹车盘生成 512×512 胎纹与胎壁字样感贴图、256×256 金属拉丝轮毂+中心盖+螺栓孔（含两款改装轮毂）与 256×256 打孔划线刹车盘+高性能红色卡钳。
4. **贴图采样与 FXAA 抗锯齿**：内嵌贴图上限提高至 2048px 并对 ≤256px 小贴图做 2× Catmull-Rom 锐化放大，支持扩展时启用各向异性过滤（流畅 1x / 均衡 4x / 高清 8x）；`glrender.h` 新增带自动回退的 GLES 2.0 FBO FXAA 后处理（支持 `GL_OES_depth24` 时优先使用 24-bit 深度），由画质档实时控制（流畅关 / 均衡标准 FXAA / 高清高清 FXAA+微锐化），HUD 与中文界面文字在解析后绘制不受模糊影响。

## 1.2.3 左右分屏实景首页、全车外观精致化与特斯拉 Model 3 / Model Y 接入

1. **首页左右分屏实景布局**：主菜单重构为顶部标题栏 + 左侧约 60% 实景近景展车区 + 右侧约 40% 竖排半透明玻璃菜单。原生投影矩阵通过 `wsProjShiftX`（`Workshop::MENU_PROJ_SHIFT_X = 0.34f`）平滑离轴偏移，将主车与转盘居中呈现于左侧约 60% 视口并拉近机位（`MENU_DIST = 5.45m`、`FOV = 40°`），支持左侧单指 360° 拖动环绕；右侧竖排菜单在紧凑与标准横屏下均保证全部交互按钮 ≥48dp（配 `ScrollView` 防矮屏裁切），开赛推镜与进入/退出工坊平滑滑镜转场全部保留。
2. **全车外观精致化与近景画质提升**：升级全 5 台车的车漆金属随角异色（flop）与双层清漆（宽柔金属反射+锐利漆面清漆）、玻璃高光闪烁与菲涅尔透射、镜面镀铬与哑光黑饰件对比分离、拉丝轮毂中心桶部遮蔽、打孔刹车盘/烤漆卡钳、灯罩聚碳酸酯菲涅尔反光及按各车轮距/胎径定制的三层羽化接触阴影（比赛车辆同步采用双层羽化地面阴影）；首页与工坊近景在均衡/高清档统一使用高质量 FXAA+微锐化并强化展厅反射品质。
3. **特斯拉 Model 3 & Model Y 完整接入**：工坊扩展至 5 台写实车辆（小米 SU7 / 领克 08 / 法拉利 458 / 特斯拉 Model 3 / 特斯拉 Model Y），`scripts/process_tesla.py` 将两车均归一化至 4.50m 并切分 11 个独立交互/滚动节点（四车门、前备箱、Model 3 后备箱 / Model Y 掀背尾门、四滚动轮且卡钳固定，内置暗色内衬防露洞）；接入 `Paint1Mtl` 换色/车衣、专属矩阵 LED 大灯与 C 形 LED 尾灯贴图/法线（含前雾灯与主大灯分层 UV 映射）、尾翼/轮毂/底盘灯/尾焰/联动尾门 3D 车牌挂点、5 车 AI 对手池混排、首页实景展车及完整 CC-BY-4.0 署名（`wintrez` / `tonielpro520`），旧版 `ws_*` 存档完全兼容。

## 本轮已执行的验证（1.2.3）

- Python 资源单元测试：`PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v`（22 项全部通过，含新增 `test_tesla_assets.py` 校验 Model 3 / Model Y GLB 结构、11 节点、≤100k 面预算、材质/方位及 CC-BY 署名）。
- C++ 原生单元测试：`raceinput_test.cpp`、`citylayout_test.cpp`、`carcustom_test.cpp`（升级覆盖五车挂点/交互/专属灯腔/接触阴影、左侧 60% 首页离轴构图常量与旧存档兼容）、`racemechanics_test.cpp` 全部通过。
- 在线更新纯 JVM 测试：`UpdateManifestTest`（86 项断言通过）。
- 全量 Java 编译：`javac -encoding UTF-8`（JDK 17 + `android-36/android.jar`）编译全部主源码与 `androidTest` 通过。
- NDK arm64-v8a 编译链接：Android NDK 28.2.13676358 编译并链接 `libneonrush.so` 成功。
- 本轮**未执行**：APK 构建打包、Android Lint、真机左右分屏首页排版目视验收、全车近景漆面/玻璃/灯腔/阴影实机观感、特斯拉 Model 3/Y 门盖开合与配件挂点实机检查及帧率实测。

## 1.2.4 QQ 飞车式操控手感全面重构（仅操控/物理/镜头/按键/AI）

参考开源街机赛车 `kart-royale`（MIT, Ryan Campbell）的单权威转向机、非对称回正、零位置滞后追尾镜头与漂移断触容错思路，并结合实测代码根因分析，仅重构操控链路，不触碰视觉着色器、工坊、在线更新及任何已有存档键。

### 1.2.3 操控差的根因诊断
1. **双重串行低通滤波导致转向迟钝与抽搐**：旧版 `integrate` 先以 `exp(-dt*12)` 滤 `steer`，再以 `exp(-dt*7)` 滤 `yawRate`，左右换向延迟高达 ~450 ms；高速时 `(speed/2.7)*tan(0.085)` 反而达到 3.15 rad/s，导致高速一碰就飘、松手回正过冲。
2. **风阻公式错乘 `topSpeed` 锁死加速**：旧版 `0.00042 * v^2 * sp.topSpeed` 将 `topSpeed` 乘进风阻（而非除），普通模式 20 m/s 即遇巨额风阻，推背感与极速严重受限；且缺少倒车挡。
3. **左右转向键不可滑动切换**：每个 `HoldButton` 独占 `onTouchEvent`，左拇指从 `◀` 滑到 `▶` 时触发滑出丢输入，无法完成 S 弯与漂移反打。
4. **漂移反打方向打架与掉速过猛**：旧版漂移时反打会让普通转向项压过 `extraYawBias`，出现车身右漂但轨迹左拐的反直觉现象；且 `driftDragMul=0.095` 掉速偏重，无断触容错。
5. **撞墙 1.3x 弹飞与 `cos²` 卡墙减速**：旧版碰撞加 30% 反弹并重复投影速度到车头方向，斜撞护栏容易弹飞或连续几帧把车速清零卡死。
6. **追尾镜头位置滞后与转向反向**：旧版对 `camX/camZ` 做 `lerp(k=9)` 在 70 m/s 产生 ~7.8 m 稳态落后；`yawTarget = heading - steer*0.11` 符号与转向相反，导致镜头背离弯道且无前方弯道预判。

### 1.2.4 手感参数表（`racemechanics.h` / `game.cpp` / `TouchControlState.java` / `GameSettings.java`）

| 模块 | 参数名 | 数值 | 说明 |
| --- | --- | --- | --- |
| 物理步进 | `fixedDt` / `maxSubsteps` | `1/120 s` / `6` | 帧率无关子步进，每子步直采最新原子输入，消除 30/60/120Hz 差异 |
| 转向死区 | `steerDeadzone` | `0.02` | 极小死区并重映射，按下首帧即响应 |
| 转向机速率 | `steerLoadLow` / `High` | `12.5` / `8.0 /s` | 线性建角，低速灵活、高速沉稳 |
| 反打/回正 | `steerCrossRate` / `ReturnRate` | `24.0` / `15.0 /s` | 跨零反打 ≤ 45 ms；回正末段 `0.10` 柔和收敛不抽搐 |
| 速度衰减角速度 | `maxYawBase` / `yawSpeedDecay` | `2.15 rad/s` / `0.0155` | 20/50/85 m/s 峰值角速度约 `1.60 / 1.18 / 0.91 rad/s` |
| 横摆跟踪 | `yawTrackRate` / `driftYawTrackRate` | `22.0` / `19.0 /s` | 消除双重滞后，指令与车头紧跟 |
| 转向灵敏度 | `cfg_steer_sens`（新键） | `0.60 ~ 1.50`（默认 `1.00`） | 设置页滑杆持久化（60%~150%），缩放转向速率与角速度幅度 |
| 视觉同步 | `wheelSteer` / `bodyRoll` / `bodyPitch` | `±0.50` / `±0.16` / `-0.028~+0.036 rad` | 前轮转角、修正后向外侧倾与加减速俯仰同步 |
| 加速与风阻 | `powerScale` / `aeroDrag` | `1.48x` / `4.2*(v/top)^2` | 修正风阻并强化中低速推背感，0→144 km/h 约 3.4 s |
| 刹车与倒车 | `brakeScale` / `reverseAccel` / `maxReverseSpeed` | `1.85x` / `11.5 m/s²` / `14.0 m/s` | 强效刹车，刹停继续按住平滑切入倒挡（`gear=0` 显示「倒挡」） |
| 街机抓地/路肩 | `latGripDamp` / `shoulderGripMin` | `9.5 /s` / `0.78` | 高抓地防甩尾失控，路肩平滑渐变过渡 + `visY` 阻尼滤波 |
| 撞墙防弹防卡 | `wallBounce` / `wallAlignRate` / `wallHardDriftBail` | `0.04` / `7.5 /s` / `13.5 m/s` | 取消弹飞，按撞角温和减损并自动沿护栏偏转车头防卡死 |
| 漂移触发与角度 | `minEntrySpeed` / `minEntrySteer` / `maxVisualAngle` | `14.0 m/s` / `0.15` / `0.49 rad` | 方向+漂移易入漂；内打 `1.68x` 切弯、回中 `1.12x`、反打 `0.34x` 扩弧不反向 |
| 漂移掉速与小喷 | `driftDragMul` / `minMiniBoostTime` / `carryGraceTime` | `0.058` / `0.30 s` / `0.45 s` | 轻掉速保弯速；≥0.30 s 松漂触发 0.72–1.10 s 小喷（`+10.5 m/s²`）；未成喷断触 0.45 s 续气；连漂不打断当前小喷 |
| 氮气爆发 | `bigNitroSpeedMul` / `bigNitroSurgeAccel` | `+32%` / `+12.5 m/s²` | 满槽大喷前 0.44 s 爆发推背 + 相机推进拉伸 |
| 追尾镜头 | `bearRate` / `curvLead` / `FOV` / `shake` | `10.5/s` / `±0.16 rad` / `55°~84°` / `≤0.35` | 零位置稳态滞后、前方弯道+转向预判、漂移外侧 3/4 构图、加速 FOV 与氮气推进、克制微震不晕 |
| 触控与按键 | `TouchControlState` / 透明度 / 按下缩放 | 滑切零死区 / `0.80` / `0.92x` | 左 `◀▶` 支持水平滑动切向不丢输入，右拇指热区（油门/刹车/漂移/氮气）可见框优先防误触，顶部与设置页双入口自动油门开关 |
| AI 同步适配 | 双前瞻距离 / 滞回漂移 / 护栏排斥 | `0.0125` 入漂 / `0.0075` 出漂 | 匹配新物理弯速与漂移小喷，修正边界排斥符号，禁误入倒挡 |

## 本轮已执行的验证（1.2.4）

- Python 资源与署名单元测试：`PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v`（22 项全部通过）。
- C++ 原生单元测试（`-Wall -Wextra`）：`raceinput_test.cpp`、`citylayout_test.cpp`、`carcustom_test.cpp`、`racemechanics_test.cpp`（新增转向响应/跨零反打/无抽搐回正/速度衰减/灵敏度/前轮转角、加速/刹车/倒车/氮气爆发、漂移角度微调/断触续气/连漂小喷、撞墙防弹防卡/路肩平滑、零滞后弯道预判镜头及三赛道 AI 完整单圈闭环回归，全部通过）。
- JVM 离线单元测试：`TouchControlStateTest`（204 项断言：左右滑切零丢帧、滑出释放与滑回恢复、双向同按中立与独立抬指、四指并发+刹车优先、可见框优先防邻键误触、左手模式滑切）与 `UpdateManifestTest`（86 项断言）全部通过。
- 全量 Java 编译：`javac -encoding UTF-8`（JDK 17 + `android-36/android.jar`）编译全部主源码与 `androidTest` 通过。
- NDK arm64-v8a 编译链接：Android NDK 28.2.13676358 编译并链接 `libneonrush.so` 零警告通过。
- 本轮**未执行**：APK 构建打包、真机手势实测与设备端 `RaceControlInstrumentation` 跑测、真机体感（转向灵敏度默认档、漂移/连漂节奏、镜头眩晕度、拇指热区舒适度）实际驾驶验收。

