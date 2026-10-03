# 数据、字体和情景标记

- 地理几何来自 OpenStreetMap contributors，适用 [Open Database License 1.0](https://www.openstreetmap.org/copyright)。`data/demo/harbin-hourly-v2.zip` 中的 `scene.json` 为包含 OSM 几何的衍生数据库，按 ODbL 提供。来源文件名、日期、OSM编号及散列保存在场景内，不包含地图瓦片。
- 背景数据源：[Geofabrik 中国下载页](https://download.geofabrik.de/asia/china.html)。原始黑龙江 PBF 不加入 Git 仓库；展示使用离线几何，无公共瓦片批量下载。
- 站点位置引用真实停车设施；既有/新建身份、设备、需求、年度变化、公交安排、电气连接、费用等为情景设定，不是现实设施普查或实测运营。
- 建筑高度优先公开标签，缺失时按规则示意；不主张准确复原建筑立面。
- `NotoSansSC-Regular.otf` 字体保留在 `Unreal/HarbinCharge/Content/Fonts`，随附原 SIL Open Font License，发布时必须保留。
- 代码按上级仓库许可证；UE 引擎与引擎素材不重新授权、不随源码上传。编译运行遵守 Epic 的适用许可。
