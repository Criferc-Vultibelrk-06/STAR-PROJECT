# STAR-PROJECT · 远星

UE 5.8.4 单机深空探索原型。当前系统包含一颗有可见光球的恒星，以及一颗基准半径 1,500 公里的岩石行星，基准球面面积约 2,827 万平方公里。赤道上的子午港（Meridian Port）是出生地。


## Windows 试玩

本轮的行星参数、大气模型、城市制作流程与后续里程碑见[四行星星系制作方案](Docs/FourPlanetSystem.md)。在游戏中按住 **V** 可查看当前位置的大气数据。

从 [GitHub Releases](https://github.com/zhanbo1208/STAR-PROJECT/releases) 下载 Windows x64 压缩包，完整解压后运行 `Windows/StarProject.exe`。本地导航与探索试玩版入口为 `Build/SurveyFlight/Windows/StarProject.exe`。

| 操作 | 按键 |
|---|---|
| 行走、飞行与转向 | WASD、鼠标 |
| 登船、接地后离船 | E |
| 打开导航簿、关闭导航簿 | N、Esc |
| 扫描附近目标、记录当前位置 | R、M |
| 低速精调（2.5 m/s） | 按住左 Alt，配合方向键 WASD 或升降键 |
| 手动存档、继续最近存档 | F5、F9 |
| 在快线站台乘车或召车 | T |
| 查看环境仪表 | 按住 V |
| 地质交易所领取矿点坐标、岩芯场登记样品 | 步行到柜台前按 F |
| 岩芯柜放气、重新加压 | 在同一柜台旁按 G，再按一次切换 |
| 步行跳跃、驾驶上升 | 空格 |
| 下降、加速 | 左 Ctrl、左 Shift（高空巡航随高度加速） |

人物从子午港的中央停机坪出发。向东步行约 74 米到子午快线站台，出现提示时按 T 乘车。列车沿高架线抵达主城市民广场，单程约 100 秒，到站自动下车，可在对侧站台呼叫列车。南、北停机坪均可降落，飞船接地后按 E 离船。升空后可朝北纬 5°、东经 19° 的山脊飞行，再到南纬 10°、东经 25° 的盆地降落。HUD 显示目标直线距离、相对于真北的方位、相对于机头的转向角、离脚下支撑面的高度和垂直速度。进入目标停机坪 2 km 范围会显示坪号和水平偏差。接近中心后按住左 Alt + 左 Ctrl 缓降，出现 Touchdown 后按 E 离船。

按 N 可以选择市民广场或 19 个停机坪，也可输入十进制经纬度（北、东为正）绘制地表目标。按 R 扫描 1.5 km 内的地物；按 M 记录当前位置，包括飞行高度。在导航簿中选中记录即可重命名或再次导航。

到市民广场下车后，从站台中心向东约 38 m、向北约 25 m 可找到 **Geological Exchange**。步行到柜台前按 F，导航簿会选中约 6.3 km 外的 **Quarry 04**。抵达岩芯场后离船，在样品柜台按 F 可登记柱状玄武岩。环境仪表的海拔以基准球面为零，着陆 HUD 的 AGL 以脚下支撑面为零。

正常游戏每 30 秒自动保存；在导航簿点击 Save and quit 可立即保存并退出，下一次启动自动继续。存档交替写入两个槽位；最近的槽位损坏时尝试另一个。已着陆的位置在读档时重新检查地形和可站立表面。乘快线期间保存会在该班车的目的站继续。`Preview/index.html` 可以离线打开，是最早的光滑测试球原型。

## 打开工程与构建

1. 安装 Git LFS，克隆仓库并运行 `git lfs pull`，获取关卡和材质。
2. 准备 Windows 版 UE 5.8.4、Visual Studio 2022 C++ Build Tools、Windows SDK 和 .NET Framework 4.8 SDK。
3. 在项目目录运行 `.\BuildEditor.ps1 -EngineRoot '你的 UE_5.8 目录'`。用对应的 Unreal Editor 打开根目录的 `StarProject.uproject`，默认关卡为 `/Game/Survey/SurveySystem`。
4. 运行 `.\PackageWindows.ps1 -EngineRoot '你的 UE_5.8 目录'` 生成 Windows Development 包。使用 `-ArchiveDirectory "$PWD/Build/SurveyFlight"` 可指定本轮试玩包目录。脚本在 Build 下创建临时工程入口，通过目录联接读取源码和资产。
5. 在 UE 自动化测试窗口运行 `StarProject` 分组，或启动 Development 游戏时传入 `-ExecCmds="Automation RunTests StarProject." -TestExit="Automation Test Queue Empty"`。

跨进程读档验证可运行 `Tools/TestCheckpointRestart.ps1`。它依次在港口、野外和高空执行保存退出与重新启动，使用独立测试槽位。

## 场景制作起点

在 World Outliner 中展开 **System**，可选择恒星、行星和远景星空。**Survey Sites** 下的 Equatorial Landing、Ridge Crest、Impact Basin 是着陆区、山脊和盆地的编辑定位点。星体之间的距离约 24,000 km，恒星半径约 1,260 km。光球使用带表面变化和边缘变暗的自发光材质，方向光按恒星位置照射行星；该关卡采用固定光照方向。

行星六个面各分为 36 块。近处使用细网格，远处使用粗网格，切换距离带回差。两级网格的边界顶点一致，物理查询始终使用细网格。地表材质由海拔、坡度及程序纹理决定。已保存的材质和关卡位于 `Content/Survey`，UE Python 资产创建脚本在 `Tools`。

子午港沿赤道谷地展开。中央尖塔周围聚集退台高楼，中圈逐步降低，外围工坊与住宅顺着冲积缓坡散布。独立空港设 3 个轻型、16 个大型停机位，以及四个卫星指廊、塔台和维修机库。快线沿霜原进入主城，站旁是公共穹顶和总部尖塔。在 World Outliner 中选择 **Survey Sites → Meridian Port** 可定位据点。建筑布局在 `Source/StarProject/SurveyPort.cpp` 中编辑，`Tools/BuildSurveyPort.py` 用于设置材质、关卡位置和地标。离开港区可进入碎石带。山脊沿坡分布层状岩台，撞击盆地边缘分布抛射岩块，盆底可见干裂纹理。着陆区留有飞船起降和人物通行空间。在 World Outliner 的 **System → Surface geology** 中可定位岩石实例，六种岩石网格及其材质位于 `Content/Survey/Geology`。

若要重做岩石资产，先在 Blender 中运行 `Tools/CreateRockMeshes.py`，再在完整的 Unreal Editor 中运行 `Tools/CreateGeologyAssets.py` 导入模型并生成三级细节模型与材质。重建基础关卡后，运行 `Tools/PlaceSurveyGeology.py` 恢复岩石分布。直接打开仓库中的关卡即可试玩。

## 更新0.4.0

在原有基础上扩充该行星（#1）半径至约1500km，主城区白模面积约54km^2。空港扩大并远离主城区约15.04km。

## 更新0.5.0

优化行星主城材质，添加简易导航系统以及存档功能

## 注意 Reminder
该项目由CODEX（CHATGPT 6.2Astra）主导，请注意分辨
This project is currently dominated by CODEX (CHATGPT 6.2 Astra). Please pay attention
