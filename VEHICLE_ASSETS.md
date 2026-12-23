# 离线车辆模型

## 来源和许可

- `app/src/main/assets/models/XiaomiSU7.glb`（主车模 1）：Sketchfab 的 **Xiaomi SU7**，CC-BY-4.0 许可，作者 GT Cars: Hyperspeed（https://sketchfab.com/Car2022），经 `scripts/process_su7.py` 离线归一化（4.50m、贴地居中、+Z 朝前）并按连通分量切割为 11 个独立结构节点（`body`、`wheel_fl/fr/rl/rr`、`door_fl/fr/rl/rr`、`hood`、`trunk`，共 92,434 三角面 / 24 材质 / 18 张内嵌 PNG 贴图，附加前/后暗色内衬盒避免开合露洞）。APK 内附 `XiaomiSU7-LICENSE.txt` 并在 `THIRD_PARTY_NOTICES.txt` 保留完整署名：
  > This work is based on "Xiaomi SU7" (https://sketchfab.com/3d-models/xiaomi-su7-ca2cda599f5341068c992c9f44551bf9) by GT Cars: Hyperspeed (https://sketchfab.com/Car2022) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- `app/src/main/assets/models/LynkCo08.glb`（主车模 2）：Sketchfab 的 **lynk and co 08**，CC-BY-4.0 许可，作者 MattDoesBlender（https://sketchfab.com/MattDoesBlender），经 `scripts/process_lynkco08.py` 离线去除内饰（丢弃 123,430 面 INT 组）、保留 11 个独立结构节点（`body`、`wheel_fl/fr/rl/rr`、`door_fl/fr/rl/rr`、`hood`、`trunk`）并添加暗色座舱/机舱/后备箱内衬、赋 11 套 PBR 材质、归一化至 4.50m（宽 2.025m × 高 1.567m × 长 4.500m，+Z 朝前，贴地居中）并使用 `gltfpack -si 0.50 -sa -km -kn -noq` 减面至 99,198 三角面（浮点属性无量化扩展）。APK 内附 `LynkCo08-LICENSE.txt`：
  > This work is based on "lynk and co 08" (https://sketchfab.com/3d-models/lynk-and-co-08-9a2877b50c004e66a6650ebbf1fc1afa) by MattDoesBlender (https://sketchfab.com/MattDoesBlender) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- `app/src/main/assets/models/Ferrari458-preview.glb` 与 `Ferrari458-race.glb`（主车模 3，法拉利 458）：Sketchfab 的 **Ferrari 458 Italia | Detailed PBR Car Model**，CC-BY-4.0 许可，作者 uliana（https://sketchfab.com/uliana-）。经 `scripts/process_ferrari458.py` 解码量化属性为标准浮点 GLB，统一归一化至 4.50m（宽 2.245m × 高 1.195m × 长 4.500m，+Z 朝前，贴地居中）：
  - `Ferrari458-preview.glb`（工坊预览高模，302,728 三角面，保留完整内饰与 V8 发动机）：切割 9 个独立节点（`body`、`wheel_fl/fr/rl/rr`、`door_fl/fr`、`hood` 前备箱盖、`trunk` 后置 V8 透明玻璃引擎舱盖，并添加前备箱暗色内衬盒）。
  - `Ferrari458-race.glb`（比赛 LOD，93,780 三角面，去内饰）：切割 5 个独立节点（`body` + 4 滚动轮 `wheel_fl/fr/rl/rr`，制动卡钳固定在车身），同时**加深玻璃不透明度（alpha ≥ 0.78）并在座舱内部置入轻量不透明暗色座舱壳（`CabinShellMtl`）**，杜绝透过玻璃看到空座舱。
  - 车漆通道复用 `Rosso__natural_clearcoat`（并兼容 `Intake__shaded_return`）；换轮毂时隐藏原厂轮辐/中心盖并保留原厂 P-Zero 轮胎、碳陶刹车盘与红色卡钳；尾翼、底盘灯、中置排气火焰与 3D 车牌均已单独标定挂点。APK 内附 `Ferrari458-LICENSE.txt`：
  > This work is based on "Ferrari 458 Italia | Detailed PBR Car Model" (https://sketchfab.com/3d-models/ferrari-458-italia-detailed-pbr-car-model-635c66af95794db0bf956e15f2eba29e) by uliana (https://sketchfab.com/uliana-) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- `app/src/main/assets/models/TeslaModel3.glb`（主车模 4，特斯拉 Model 3）：Sketchfab 的 **Tesla M3 model**，CC-BY-4.0 许可，作者 wintrez（https://sketchfab.com/wintrez）。经 `scripts/process_tesla.py` 离线统一车漆为 `Paint1Mtl`、分离 13 套 PBR 材质（含独立刹车盘/红色卡钳/前后灯腔/熏黑全景玻璃/哑光黑饰件/镀铬/木纹内饰）、去除烘焙美规牌照并添加前备箱/后备箱暗色内衬、切分 11 个独立节点（`body`、`wheel_fl/fr/rl/rr`、`door_fl/fr/rl/rr`、`hood` 前备箱、`trunk` 后备箱，制动卡钳固定于车身）、归一化至 4.50m（宽 2.010m × 高 1.396m × 长 4.500m，+Z 朝前，贴地居中）并经 `gltfpack -sa -km -kn -noq` 减面至 92,077 三角面（1.98 MB，浮点属性无量化）。APK 内附 `TeslaModel3-LICENSE.txt`：
  > This work is based on "Tesla M3 model" (https://sketchfab.com/3d-models/tesla-m3-model-3a602469d7874d1397efa67182198705) by wintrez (https://sketchfab.com/wintrez) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- `app/src/main/assets/models/TeslaModelY.glb`（主车模 5，特斯拉 Model Y）：Sketchfab 的 **2021 Tesla Model Y**，CC-BY-4.0 许可，作者 tonielpro520（https://sketchfab.com/tonielpro520）。经 `scripts/process_tesla.py` 离线统一车漆为 `Paint1Mtl`、分离 12 套 PBR 材质（含 Uberturbine 轮毂、独立刹车盘/红色卡钳、全景深色天幕玻璃、黑化窗框与饰件）、添加座舱/前备箱/掀背尾舱暗色内衬、切分 11 个独立节点（`body`、`wheel_fl/fr/rl/rr`、`door_fl/fr/rl/rr`、`hood` 前备箱、`trunk` 掀背尾门，制动卡钳固定于车身）、归一化至 4.50m（宽 1.922m × 高 1.563m × 长 4.499m，+Z 朝前，贴地居中）并经 `gltfpack -sa -km -kn -noq` 减面至 90,917 三角面（1.90 MB，浮点属性无量化）。APK 内附 `TeslaModelY-LICENSE.txt`：
  > This work is based on "2021 Tesla Model Y" (https://sketchfab.com/3d-models/2021-tesla-model-y-59e2ead369984b1a85c800ff6cf6789d) by tonielpro520 (https://sketchfab.com/tonielpro520) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- `app/src/main/assets/models/kenney/*.glb`（赛道 3「霓虹竞技场」道具包，10 个精选低模共 152.4 KB / 1,976 面）：**Kenney Racing Kit**，CC0 1.0 Universal 许可，作者 Kenney（https://kenney.nl/assets/racing-kit），经 `scripts/prepare_kenney_track_assets.py` 校验打包并在构建赛道 3 时通过 `cgltf` 直接烘焙进静态世界 VBO（零额外 Draw Call）。APK 内附 `models/kenney/LICENSE.txt`。
- 光照/反射着色器参考：**kart-royale**（MIT License，Copyright (c) 2026 Ryan Campbell），借鉴移植了环境反射地平线明暗分界（horizon terminator）与清漆层保色度反射（chroma-preserving lacquer）思路，完整 MIT 声明写入 `THIRD_PARTY_NOTICES.txt`。
- `app/src/main/assets/models/parts/spoiler-pack.glb`（尾翼包，CC-BY-4.0，作者 DevPoly3D）：精选 4 款不同造型尾翼（竞速低翼/街道尾翼/双层赛道翼/GT 巨翼），APK 内附 `spoiler-pack-LICENSE.txt`：
  > This work is based on "Ultimate Car Spoiler Pack | Game-Ready" (https://sketchfab.com/3d-models/ultimate-car-spoiler-pack-game-ready-61834dfc0ef444e8a41e10477dd5318c) by DevPoly3D (https://sketchfab.com/DevPoly3D) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- `app/src/main/assets/models/parts/wheel-rim.glb`（锻造多辐轮毂，CC-BY-4.0，作者 ✮𝖀𝖓𝖋𝖔𝖗𝖌𝖊𝖙𝖙𝖆𝖇𝖑𝖊 𝕹𝖆𝖒𝖊✮）：7,468 三角面，加载时将 +Z 轮轴重映射为 +X 朝外并归一化，APK 内附 `wheel-rim-LICENSE.txt`：
  > This work is based on "Car Wheel / rim" (https://sketchfab.com/3d-models/car-wheel-rim-232904121fff4e558b55ce724df7e47f) by ✮𝖀𝖓𝖋𝖔𝖗𝖌𝖊𝖙𝖙𝖆𝖇𝖑𝖊 𝕹𝖆𝖒𝖊✮ (https://sketchfab.com/austinchasejez23) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- `app/src/main/assets/models/parts/wheel-work-emotion.glb`（Work Emotion CR-KAI 竞速轮毂，CC-BY-4.0，作者 NERO）：加载时跳过 `Tire_Tire.002_0` 轮胎节点（保留 4,373 面轮毂/螺栓/中心盖）以贴合车辆原胎，APK 内附 `wheel-work-emotion-LICENSE.txt`：
  > This work is based on "Racing Wheel - Work Emotion CR-KAI" (https://sketchfab.com/3d-models/racing-wheel-work-emotion-cr-kai-3025fa1677784df99abcf1cd2a30c5fa) by NERO (https://sketchfab.com/gordeykomark) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- `app/src/main/assets/models/ToyCar.glb`（回退车模）：Khronos glTF Sample Assets 的 **ToyCar**，CC0；原始车模 Guido Odendahl，扩展/场景 Eric Chadwick。当 `XiaomiSU7.glb` 缺失或加载失败时自动回退至该模型；若仍失败则回退至程序化低模。
- 上游：https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/ToyCar
- 下载：https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/main/Models/ToyCar/glTF-Binary/ToyCar.glb
- 原始文件 5,422,412 字节，SHA-256：`01a60862de55cd4b9f3acfab0b0def86451800f9c42467fcd61052c16cb9838c`。原文件保持不变，APK 内附 `ToyCar-LICENSE.md`。
- `cpp/third_party/cgltf.h`：cgltf v1.15，MIT，含 MIT 授权的 jsmn；SHA-256 `e378a21c084bf1f288bb799de827bb26906efb024255f1ecf1705ea13f11c6ec`。
- `cpp/third_party/stb_image.h`：stb_image v2.34，选用 Public Domain 授权；SHA-256 `dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020`。
- 两个库的完整授权保留在头文件，分发声明另附于 APK 的 `THIRD_PARTY_NOTICES.txt`。

## 接入方式

- Java 在 GL 线程的 `onSurfaceCreated` 传递 `AssetManager`，C++ 在该线程读取内嵌 GLB，使用 cgltf 校验并解码，stb_image 只启用 PNG。
- 仅加载 `ToyCar` 和 `Glass` 节点；`Fabric` 是展示底座，不能计入车辆包围盒或绘制。
- 应用原始节点变换后，统一缩放至车长 4.50 米，底部置于 Y=0；宽 2.19 米、高 1.36 米，+Z 向前。保留现有车辆物理和目录参数。
- 车身/玻璃共 91,331 个三角形，5 张 1024×1024 车辆贴图。网格与纹理只在 GL 上下文初始化时上传，所有近距离车辆共享 GPU 资源，不逐帧重建车身。
- GLES 2.0 独立材质通道：基础色、金属度/粗糙度、ORM 遮蔽、切线空间法线、发光、清漆近似；缺失切线时从三角形 UV 生成。天空色用于解析环境反射，玻璃使用菲涅尔透明近似。
- 从源贴图的绿色车漆区域生成选色遮罩，保留贴花、金属饰件和发光灯色。
- 主车始终使用外部模型；距相机 65 米内对手使用同一模型，其余使用原有程序化车模。加载、纹理或 shader 链接失败也回退至程序化车模。
- 先绘制全部不透明车身，再按距离从远到近绘制玻璃。GL 上下文重建时重新创建引擎与车辆 GPU 资源。

## 当前限制

- 六款车辆共享一套外观网格，仅涂装与既有动力参数不同；没有独立车轮转动或转向骨架。
- 玻璃不支持真实折射；未接入 HDR 环境贴图、阴影贴图及完整 glTF 扩展渲染。
- 原有赛道/场景仍是程序化几何，因此整体仍非照片级真实感。
- 不依赖 AI 图片服务或运行时网络，也没有修改其鉴权配置。

## 验证

```sh
# 已安装 Gradle 和 Android SDK/NDK 的环境
# 在 NeonRush 目录下执行
gradle :app:assembleDebug
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb shell am start -n com.neonrush.game/.MainActivity
adb logcat -d -s CarAsset:I ApexCircuit:I AndroidRuntime:E
```

资源测试检查原始哈希、GLB/PNG 结构、车辆节点和比例、材质通道，以及已构建 APK 中的模型/许可一致性。真机日志应包含 `loaded ToyCar: 91331 triangles, 5 textures` 与 `detailed vehicle=1`。

后续操控改进中已将返回键处理移至系统回调与低版本 onBackPressed 兼容入口，`:app:lintDebug` 已通过。
