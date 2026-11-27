# STAR-PROJECT · 远星

UE 5.8.4 单机深空探索原型。当前系统包含一颗有可见光球的恒星，以及一颗基准半径 250 米的岩石行星。缩尺便于从地面起飞，在短距离内检查地形轮廓、明暗交界和降落手感。

## Windows 试玩

从 [GitHub Releases](https://github.com/zhanbo1208/STAR-PROJECT/releases) 下载 Windows x64 压缩包，完整解压后运行 `Windows/StarProject.exe`。本地构建的同一入口在 `Build/Native/Windows/StarProject.exe`。

| 操作 | 按键 |
|---|---|
| 行走、飞行与转向 | WASD、鼠标 |
| 登船、接地后离船 | E |
| 步行跳跃、驾驶上升 | 空格 |
| 下降、加速 | 左 Ctrl、左 Shift |

人物从赤道零经度附近出发。升空后可朝北纬 5°、东经 19° 的山脊飞行，再到南纬 10°、东经 25° 的盆地降落。HUD 首行显示相机离当地地面的高度，TERRAIN 显示地表相对于基准球面的高程。`Preview/index.html` 可以离线打开，是最早的光滑测试球原型。

## 打开工程与构建

1. 安装 Git LFS，克隆仓库并运行 `git lfs pull`，获取关卡和材质。
2. 准备 Windows 版 UE 5.8.4、Visual Studio 2022 C++ Build Tools、Windows SDK 和 .NET Framework 4.8 SDK。
3. 在项目目录运行 `.\BuildEditor.ps1 -EngineRoot '你的 UE_5.8 目录'`。用对应的 Unreal Editor 打开根目录的 `StarProject.uproject`，默认关卡为 `/Game/Survey/SurveySystem`。
4. 运行 `.\PackageWindows.ps1 -EngineRoot '你的 UE_5.8 目录'` 生成 Windows Development 包。脚本在 Build 下创建临时工程入口，通过目录联接读取源码和资产。
5. 在 UE 自动化测试窗口运行 `StarProject` 分组，或启动 Development 游戏时传入 `-ExecCmds="Automation RunTests StarProject." -TestExit="Automation Test Queue Empty"`。

## 场景制作起点

在 World Outliner 中展开 **System**，可选择恒星、行星和远景星空。**Survey Sites** 下的 Equatorial Landing、Ridge Crest、Impact Basin 是着陆区、山脊和盆地的编辑定位点。星体之间的距离约 24 km，恒星半径约 1.26 km。光球使用带表面变化和边缘变暗的自发光材质，方向光按恒星位置照射行星；该关卡采用固定光照方向。

行星六个面各分为 16 块。近处使用细网格，远处使用粗网格，切换距离带回差。两级网格的边界顶点一致，物理查询始终使用细网格。地表材质由海拔、坡度及程序纹理决定。已保存的材质和关卡位于 `Content/Survey`，UE Python 资产创建脚本在 `Tools`。

从赤道着陆区向东步行可穿过碎石带。山脊沿坡分布层状岩台，撞击盆地边缘分布抛射岩块，盆底可见干裂纹理。着陆区留有飞船起降和人物通行空间。在 World Outliner 的 **System → Surface geology** 中可定位岩石实例，六种岩石网格及其材质位于 `Content/Survey/Geology`。

若要重做岩石资产，先在 Blender 中运行 `Tools/CreateRockMeshes.py`，再在完整的 Unreal Editor 中运行 `Tools/CreateGeologyAssets.py` 导入模型并生成三级细节模型与材质。重建基础关卡后，运行 `Tools/PlaceSurveyGeology.py` 恢复岩石分布。直接打开仓库中的关卡即可试玩。

## 注意 Reminder
该项目由CODEX（CHATGPT 6.2Astra）主导，请注意分辨
This project is currently dominated by CODEX (CHATGPT 6.2 Astra). Please pay attention
