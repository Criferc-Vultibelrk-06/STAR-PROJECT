# 开发参考

2026-11-27 核对的起点为 main = v0.3.0 = 79425c5。v0.2.0 已建立可编辑的恒星、行星地形和起降循环；v0.3.0 加入分区地质景观和徒步岩面接触。发布页记录四项 Windows 打包测试通过，附件为 StarProject-Windows-x64-v0.3.0.zip。[Release](https://github.com/zhanbo1208/STAR-PROJECT/releases/tag/v0.3.0)

## 工具与资源选择

以下为 GitHub 调研候选。版本号属于上游项目。接入原生依赖前核对目标分支对 UE 5.8.4 的支持、许可证、编辑器与 Runtime 模块边界，并在独立分支编译、打包和跑相关测试。本次未集成这些外部依赖。当前工程显式启用 ProceduralMeshComponent。

| 用途和候选 | 对远星的适用条件及最小试验 |
|---|---|
| 美术交接 · [Blender for Unreal Engine](https://github.com/xavier150/Blender-For-UnrealEngine-Addons/releases/tag/v4.4.8) | 手工制作下一种飞船或岩石时试单资产导出。比较比例、轴向、原点、材质槽和 UE 重导入。现有六种岩石已有专用批处理。 |
| 美术交接 · [Epic Send to Unreal](https://github.com/EpicGames/BlenderTools) | 适合频繁往返编辑器。查询到的 Release 为 2.4.3，先验证 Blender 5.0.1 API 和编辑器 Python 设置。 |
| 地表噪声 · [FastNoiseLite](https://github.com/Auburn/FastNoiseLite) | MIT 源码库，有 C++ 与着色器实现。先在一个地貌区域固定种子比较坡度分布，并运行 MeshContact，尤其关注 2 cm 接触误差和出生区。 |
| 运行时网格 · [RealtimeMeshComponent](https://github.com/TriAxis-Games/RealtimeMeshComponent) | 上游插件版本 v5.3.2。只有实测网格构建或提交开销突出时才值得迁移，先对一个面比较帧时间、LOD 接缝和细网格碰撞。 |
| 飞行调试 · [Cog](https://github.com/arnaud-jamin/Cog) | Development 中观察径向速度、离地高度、近景块数；自定义数据需接项目代码。先验证打包与输入焦点。 |
| 图形诊断 · [RenderDoc](https://github.com/baldurk/renderdoc) | 独立工具。遇到地平线裂缝、材质异常或 draw call 疑问时捕获同一机位。CPU 侧先用 UE 自带 Unreal Insights。 |
| 体素 · [Voxel Plugin Legacy](https://github.com/VoxelPlugin/VoxelPluginFreeLegacy) | 可挖掘、洞穴等需求出现后再试。当前每方向一个地表半径，体积拓扑会影响行走和落地算法。 |
| 地理数据 · [Cesium for Unreal](https://github.com/CesiumGS/cesium-unreal) | 真实地理坐标或流式 3D Tiles 才值得引入。目前的 250 m 虚构行星无需地球坐标系。 |
| 地形编辑 · [RealtimeTerrain](https://github.com/manndevani/RealtimeTerrain) | 上游提供地形编辑与地理数据案例。可参考局部雕刻和数据导入；先确认球面接缝和持久化需求。 |
| 程序网格案例 · [ProceduralMeshDemos](https://github.com/SiggiG/ProceduralMeshDemos) | 供算法对照，优先复用现有 SurveyTerrain 和现有测试。 |
| 网页资产 · [glTF Blender IO](https://github.com/KhronosGroup/glTF-Blender-IO) | 若以后网页预览需要复用 Blender 模型，用单个 GLB 验证材质和尺寸。原生岩石管线使用 FBX。 |
| 网页射线检测 · [three-mesh-bvh](https://github.com/gkjohnson/three-mesh-bvh) | 预览引入高密度网格后再测射线成本，核对仓库自带 Three.js 与目标版本的配套关系。 |

## 本机美术入口

PowerShell 中可从仓库根目录调用以下命令重建模型。它会更新 FBX，运行前核对改动范围。其他机器用实际 Blender 路径替换。

```powershell
$blender = Join-Path $env:USERPROFILE 'Desktop/三维与创作软件/软件文件/blender-5.0.1-windows-x64/blender.exe'
& $blender --background --factory-startup --python-exit-code 1 --python (Resolve-Path Tools/CreateRockMeshes.py)
```

Windows 原生构建环境采用仓库指定的 UE 5.8.4、Visual Studio 2022 的 C++ 工具、Windows SDK 与 .NET Framework 4.8 SDK。[UE 下载](https://www.unrealengine.com/download) · [VS 2022 Build Tools](https://aka.ms/vs/17/release/vs_BuildTools.exe) · [.NET Framework 4.8 Developer Pack](https://dotnet.microsoft.com/en-us/download/dotnet-framework/net48)
