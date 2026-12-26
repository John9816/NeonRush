# 离线车辆模型

## 来源和许可

- 小米 SU7 Ultra（XiaomiSU7），仅左前门可开合，独立原厂尾翼可替换。
  > This work is based on "2025 Xiaomi SU7 Ultra" (https://sketchfab.com/3d-models/2025-xiaomi-su7-ultra-7b5feac3e32940b1a66b9a46fbb7122e) by Dave Love SketchFab (https://sketchfab.com/Tyler_Dave) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- `app/src/main/assets/models/LynkCo08.glb`（主车模 2）：Sketchfab 的 **lynk and co 08**，CC-BY-4.0 许可，作者 MattDoesBlender（https://sketchfab.com/MattDoesBlender），经 `scripts/process_lynkco08.py` 离线去除内饰（丢弃 123,430 面 INT 组）、保留 11 个独立结构节点（`body`、`wheel_fl/fr/rl/rr`、`door_fl/fr/rl/rr`、`hood`、`trunk`）并添加暗色座舱/机舱/后备箱内衬、赋 11 套 PBR 材质、归一化至 4.50m（宽 2.025m × 高 1.567m × 长 4.500m，+Z 朝前，贴地居中）并使用 `gltfpack -si 0.50 -sa -km -kn -noq` 减面至 99,198 三角面（浮点属性无量化扩展）。APK 内附 `LynkCo08-LICENSE.txt`：
  > This work is based on "lynk and co 08" (https://sketchfab.com/3d-models/lynk-and-co-08-9a2877b50c004e66a6650ebbf1fc1afa) by MattDoesBlender (https://sketchfab.com/MattDoesBlender) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 法拉利 458 Italia（Ferrari458），支持双门、前备箱和后引擎盖。
  > This work is based on "2011 Ferrari 458 Italia" (https://sketchfab.com/3d-models/2011-ferrari-458-italia-bb6c7fa565c04ec59cd9d0e0a4d0098c) by Ddiaz Design (https://sketchfab.com/ddiaz-design) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
- 特斯拉 Model 3（TeslaModel3），支持四门、前备箱和后备箱。
  > This work is based on "Tesla 2018 Model 3" (https://sketchfab.com/3d-models/tesla-2018-model-3-5ef9b845aaf44203b6d04e2c677e444f) by Ameer Studio (https://sketchfab.com/uchiha.321abc) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)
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

## 1.7.0 资源与验证

| 车型 | 工坊面数 | 比赛面数 | 每档内嵌图片 | 工坊 / 比赛 MiB |
| --- | ---: | ---: | ---: | ---: |
| SU7 Ultra | 198,462 | 89,269 | 37 | 4.21 / 2.44 |
| 领克 08 | 99,198 | 99,198 | 0 | 共用 2.45 |
| 458 Italia | 200,913 | 89,383 | 19 | 4.56 / 2.11 |
| Model 3 | 201,808 | 91,327 | 12 | 3.10 / 1.52 |
| Model Y | 90,917 | 90,917 | 0 | 共用 1.90 |

三台新车由 scripts/process_170.py 按 SU7 Ultra、458 Italia、Model 3 顺序读取解压后的 glTF，归一化到车长 4.50 m、+Z 向前，分离部件、重配材质、压缩 JPEG 并用 gltfpack 减面。工坊按需加载 -preview.glb，比赛使用同名无后缀 GLB（458 使用 -race.glb）。量化坐标由子节点缩放和平移还原，交互名称取自父节点。领克与 Model Y 沿用原几何，车漆、饰件、轮胎和灯腔细节由运行时生成。表中不计程序化贴图及额外挂件。

运行 bash scripts/test-offline.sh 和 bash scripts/test-gles.sh。后者可设置 CAR_CAPTURE 为已存在的目录，导出五车各三张 960×540 RGBA8 图像，原点在左下角。文件名首位按表中车型从 0 起编号，次位依次为前侧、开合和改装后侧视图。
