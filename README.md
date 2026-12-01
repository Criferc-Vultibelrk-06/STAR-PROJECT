# STAR-PROJECT · 远星

UE 5.8.4 单机深空探索原型。当前系统包含一颗有可见光球的恒星，以及一颗基准半径 1,500 公里的岩石行星，基准球面面积约 2,827 万平方公里。赤道上的子午港（Meridian Port）是出生地。


## Windows 试玩

本轮的行星参数、大气模型、城市制作流程与后续里程碑见[四行星星系制作方案](Docs/FourPlanetSystem.md)。在游戏中按住 **V** 可查看当前位置的大气数据，并对比四颗行星在相同海拔、10 km 水平光程上的绿光透射率。

从 [GitHub Releases](https://github.com/zhanbo1208/STAR-PROJECT/releases) 下载 Windows x64 压缩包，完整解压后运行 `Windows/StarProject.exe`。本次城市、飞船和环境合并构建的本地入口为 `Build/CityVesselCloud/Windows/StarProject.exe`。

| 操作 | 按键 |
|---|---|
| 行走、飞行与转向 | WASD、鼠标 |
| 船旁快速登上驾驶位、接地后从驾驶位离船 | E |
| 从驾驶位起身、从船旁进入前舱 | X |
| 舱内移动、环顾 | WASD、鼠标 |
| 在座椅后方入座、接地后从左右舱门离船 | E |
| 打开导航簿、关闭导航簿 | N、Esc |
| 扫描附近目标、记录当前位置 | R、M |
| 低速精调（2.5 m/s） | 按住左 Alt，配合方向键 WASD 或升降键 |
| 手动存档、继续最近存档 | F5、F9 |
| 在快线或城铁站台乘车或召车 | T |
| 在室内交通终端选择电梯楼层或城铁目的地 | F |
| 打开开发者菜单 | F10，Esc 或 F10 关闭 |
| 查看环境仪表 | 按住 V |
| 地质交易所领取矿点坐标、岩芯场登记样品 | 步行到柜台前按 F |
| 岩芯柜放气、重新加压 | 在同一柜台旁按 G，再按一次切换 |
| 步行跳跃、驾驶上升 | 空格 |
| 下降、加速 | 左 Ctrl、左 Shift（高空巡航随高度加速） |

驾驶时，上下移动鼠标可抬起或压低机头；左右移动可转向，并向转弯一侧轻微滚转。停止移动鼠标后，机头保持当前俯仰角和航向，左右滚转逐渐回正。

驾驶员离座后，引擎保持开启，船体在原位悬停。空中按 E 也可以离座。

新游戏从西翼 01 号机库出发。飞船可从敞开的顶部垂直起降。步行穿过机库侧门进入大厅，前往大厅中央发光的交通终端按 F，选择 Airport / arrivals。抵达后沿南侧玻璃廊道前往空港快线站台，按 T 搭乘子午快线到主城，单程约 100 秒。升空后可朝北纬 5°、东经 19° 的山脊飞行，再到南纬 10°、东经 25° 的盆地降落。HUD 显示目标直线距离、相对于真北的方位、相对于机头的转向角、离脚下支撑面的高度和垂直速度。进入目标停机坪 2 km 范围会显示坪号和水平偏差。接近中心后按住左 Alt + 左 Ctrl 缓降，出现 Touchdown 后按 E 离船。

进城时，快线在最后 1.8 km 逐渐抬升。到总站下车后沿玻璃廊走进中央枢纽，在 Civic station / lobby 终端按 F，可去街面、贸易天桥或各换乘层。五条城铁各有一辆双向列车，在站台黄线内按 T 召车，车到后再按 T 上车；乘车时移动鼠标可向四周和上下看。西侧生活、医疗、商业和住宅通过抬高的社区站与连廊相接。中央枢纽塔顶距本地地面 884 m；东侧三个公共穹顶坐落在高台上，两个活动区的外坡道可返回街面。

首次进港可在导航簿选中 01 号机库。接近至 2 km 内，HUD 显示相对坪面的进近门；先高于屋顶，进入琥珀色灯框后居中缓降。看到 Touchdown 后按 E 离船，沿坪面双排灯穿过 PASSENGER HALL 入口。

总站换乘厅设有线路图。前往医疗区选择 L02 / W1，站牌两面均显示目的地和列车状态。到西站后，沿绿色嵌条和发光十字进入医疗门厅。

按 N 可以选择市民广场或 12 个机库，也可输入十进制经纬度（北、东为正）绘制地表目标。按 R 扫描 1.5 km 内的地物；按 M 记录当前位置，包括飞行高度。在导航簿中选中记录即可重命名或再次导航。

到市民广场下车后，乘枢纽电梯到 **Trade skywalk**，沿天桥进入综合商贸中心的大圆顶。**Geological Exchange** 位于穹顶内中央通道旁，门楣朝向天桥入口。步行到柜台前按 F，导航簿会选中约 6.3 km 外的 **Quarry 04**。抵达岩芯场后离船，在样品柜台按 F 可登记柱状玄武岩。环境仪表的海拔以基准球面为零，着陆 HUD 的 AGL 以脚下支撑面为零。

正常游戏每 30 秒自动保存；在导航簿点击 Save and quit 可立即保存并退出，下一次启动自动继续。存档交替写入两个槽位；最近的槽位损坏时尝试另一个。已着陆的位置在读档时重新检查地形和可站立表面。乘快线期间保存会在该班车的目的站继续。`Preview/index.html` 可以离线打开，是最早的光滑测试球原型。

## 开发者菜单

在游戏视角按 F10。**Reset pilot + ship** 将人物和飞船放回 01 号机库，保留航点。**Load latest** 恢复最近一次有效存档，**Roll back one save** 恢复前一份有效存档；只有一份有效存档时会显示提示。菜单打开期间暂停周期性存档。

在传送列表中输入地点名称、楼层号或机库号，点击结果即可步行抵达。支持快线站台、海关、玻璃圆顶、医疗区、住宿楼各层和 12 个机库。飞行中传送会把飞船泊回 01 号机库；乘车或乘梯时传送会结束当前行程。

## 室内城区与换乘

从快线主城站进入门厅，在 Civic station / lobby 终端按 F。选择 Trade skywalk 可经玻璃廊道步行到综合贸易圆顶和两座活动圆顶；选择 City rail interchange 1 可转西区列车，2 至 5 分别通往四处海关。换乘楼层的电梯终端与列车终端相距 5 米，靠近对应标识再按 F。电梯行程约 2 秒，城铁沿实际线路行驶。

西区站北接生活商业区，南接医疗部门。商业区中央终端通往两栋住宿高层，每栋 72 层。每层以中央通廊连接两侧分区。面积按可达净楼面核算，扣除隔墙、设施和边缘余量，历史主城地块面积基准为 55.534 平方公里，空港、轨道和城郊不计入室内面积分子。

站台铺装、搪瓷和拉丝钢的纹理源文件在 `Tools/StationSurfaces`，导览柱模型源文件在 `ArtSource/Transit`。打包版自动化测试 `StarProject.Settlement.StationPassages` 检查站台顶棚、轨道侧开口、连续地坪、门洞净空和步行穿越，并保存两站实景截图。

## 打开工程与构建

1. 安装 Git LFS，克隆仓库并运行 `git lfs pull`，获取关卡和材质。
2. 准备 Windows 版 UE 5.8.4、Visual Studio 2022 C++ Build Tools、Windows SDK 和 .NET Framework 4.8 SDK。
3. 在项目目录运行 `.\BuildEditor.ps1 -EngineRoot '你的 UE_5.8 目录'`。用对应的 Unreal Editor 打开根目录的 `StarProject.uproject`，默认关卡为 `/Game/Survey/SurveySystem`。
4. 运行 `.\PackageWindows.ps1 -EngineRoot '你的 UE_5.8 目录'` 生成 Windows Development 包。使用 `-ArchiveDirectory "$PWD/Build/CityVesselCloud"` 可指定本轮试玩包目录。脚本在 Build 下创建临时工程入口，通过目录联接读取源码和资产。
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

## 更新0.6.0

构建并扩充主城内部互动面积，建立城市内部交通网络以及站内交通，合并自然模型（玄武岩露头、风蚀岩模型等）

## 注意 Reminder
该项目由CODEX（CHATGPT 6.2Astra）主导，请注意分辨
This project is currently dominated by CODEX (CHATGPT 6.2 Astra). Please pay attention

## 撞击盆地云层

Meridian 的行星体积云以平均地表为基准，云底 3 km，云顶 7 km。天空组件的底球比平均地表低 2 km，因此组件中的云底为 5 km。云使用连续的三维世界坐标噪声，由恒星向地表投下云影。40 km 是本次飞越的游戏卡门线，穿越时保持同一套天空和云渲染。盆地坐标约南纬 10°、东经 25°。驾驶时按住 V 可读基准海拔。

在 Windows Development 包上运行 `./Tools/TestBasinCloud.ps1 -Film`。测试从盆地接地位置用驾驶输入升空，再用可重复的镜头轨迹拍摄从地面至 1,100 km 的过程。性能测试在相同输出分辨率下依次关闭和开启云，逐帧写入游戏 Saved/CloudTraverse/timings.csv；录像采帧单独运行。云影对照固定在云底下方俯视同一处地面，分别记录零地表云影强度与正常强度。
