---
name: star-project-dev
description: Develop and verify zhanbo1208/STAR-PROJECT (远星), including UE planetary terrain, surface flight, Blender geology assets, offline preview and Windows builds.
---

# 远星开发

先确认工作目录和 origin，查看 git status -sb、当前提交与远端分支。需要最新进度时 fetch 并比较提交和 Release 标签。保留用户正在做的改动。版本起点和工具选型见 [开发参考](references/development.md)。

## 按改动选择入口

- 地表形状从 Source/StarProject/SurveyTerrain.cpp 入手。单位是厘米，当前基准半径 25000。Vertex 产生网格顶点，GroundRadius 用射线与细网格三角面相交计算接地半径。改变高度函数、面剖分或三角形对角线时同时核对碰撞和脚下高度。
- 绘制、恒星和 LOD 在 SurveyWorld.cpp。六面共 96 块，两级网格共边，细网格承担碰撞。用赤道到山脊、盆地再回轨道的路线检查近远切换与边界。
- 步行、登离船、局部径向升降和 HUD 在 SurveyMode.cpp。改操作时对照 Config 和 README 的键位，保留空中离船保护，分别检查相对当地地面的高度和相对基准球面的高程。
- 岩石分布在 SurveyGeology.cpp，使用 HISM。考虑出生区净空、六族岩石、八个卦限和 SurveyRock 通道；测试时走近可接触的岩面。材质与关卡的已保存版本在 Content/Survey，开工前可用 git lfs fsck 检查资产。
- 改岩石造型时用 Blender 后台运行 Tools/CreateRockMeshes.py；脚本会写入六个 ArtSource/Landforms/*.fbx。只验证导出时，将脚本复制到临时目录的 Tools 下运行。导入及三级 LOD、岩石材质由完整 UE Editor 中的 Tools/CreateGeologyAssets.py 处理。基础材质和新建关卡分别见 CreateSurveyMaterials.py、CreateSurveyMap.py。后者遇到已有地图会退出，保留已编辑地图。重建后用 PlaceSurveyGeology.py 恢复地质层并保存。
- Preview 是独立的历史 Three.js 原型，入口为 Preview/index.html；改它时运行 node Preview/smoke.cjs。

## 原生验证

从项目根目录运行 .\BuildEditor.ps1 -EngineRoot <匹配引擎目录>。核对引擎的 Engine/Build/Build.version，避免脚本自动选择另一套 UE。默认关卡为 /Game/Survey/SurveySystem。完整打包用 .\PackageWindows.ps1 -EngineRoot <匹配引擎目录>，产物在 Build/Native/Windows。使用 Development 游戏运行：

```powershell
& '.\Build\Native\Windows\StarProject.exe' '-ExecCmds=Automation RunTests StarProject.' '-TestExit=Automation Test Queue Empty' -log
```

读取本次日志中实际执行的测试名称、断言和结果。场景与 LOD 看 System.SceneFoundation，接地看 Terrain.MeshContact，起降看 Flight.SurfaceRoundTrip，岩石通行看 Geology.FieldTraverse（均带 StarProject. 前缀）。画面改动另检查相应视角。汇报时注明本机实际执行的层次与未验证部分。
