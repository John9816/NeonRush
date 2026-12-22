# 离线车辆模型

## 来源和许可

- `app/src/main/assets/models/XiaomiSU7.glb`（主车模 1）：Sketchfab 的 **Xiaomi SU7**，CC-BY-4.0 许可，作者 GT Cars: Hyperspeed（https://sketchfab.com/Car2022），由原始 glTF 打包为单文件 GLB（6,073,528 字节，92,410 三角面，32 节点 / 30 网格 / 24 材质 / 18 张 PNG 贴图）。APK 内附 `XiaomiSU7-LICENSE.txt` 并在 `THIRD_PARTY_NOTICES.txt` 保留完整署名：
  > This work is based on "Xiaomi SU7" (https://sketchfab.com/3d-models/xiaomi-su7-ca2cda599f5341068c992c9f44551bf9) by GT Cars: Hyperspeed (https://sketchfab.com/Car2022) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- `app/src/main/assets/models/LynkCo08.glb`（主车模 2）：Sketchfab 的 **lynk and co 08**，CC-BY-4.0 许可，作者 MattDoesBlender（https://sketchfab.com/MattDoesBlender），经 `scripts/process_lynkco08.py` 离线去除内饰（丢弃 123,430 面 INT 组）、按节点组与几何启发式赋予 11 套 PBR 材质（含 `Paint1Mtl` 车漆、`GlassMtl` 深色半透明玻璃、`TireMtl`/`RimMtl`/`BrakeMtl`/`CaliperMtl` 独立轮组、自发光前后灯与哑黑/亮黑饰件）、归一化至 4.50m（宽 2.025m × 高 1.567m × 长 4.500m，+Z 朝前，贴地居中）并使用 `gltfpack -si 0.50 -sa -km -kn -noq` 减面至 99,184 三角面（2,561,824 字节，浮点属性无量化扩展）。APK 内附 `LynkCo08-LICENSE.txt`：
  > This work is based on "lynk and co 08" (https://sketchfab.com/3d-models/lynk-and-co-08-9a2877b50c004e66a6650ebbf1fc1afa) by MattDoesBlender (https://sketchfab.com/MattDoesBlender) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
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
