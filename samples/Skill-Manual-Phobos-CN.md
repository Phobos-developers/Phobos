# Phobos 专用版：技能系统与 UI 全标签说明书

> 本说明书专为 **Phobos 移植版（Skill + SkillUI）** 编写，完整对齐当前 Phobos 源码实现与同目录下的纯 Phobos 示例配置 `samples/rulesmodstupid.ini`。  
> 原 Kratos 中与重度组件强耦合的专属模块（`Counter` 计数器费用、`UI.Info.*` 计数器监视、AE `Skill.*` 效果器、AE `CommandLink` 指令链、`Host`/`GiftBox`/`Vector`）在 Phobos 版中**不包含**，已从本手册剔除；所有附加效果（AE）与标记（Mark）条件均直接桥接到 **Phobos 原生 `[AttachEffectTypes]` 及其 `Groups=` 分组**。

---

## 阅读约定

本手册按 INI 配置所在段组织，顺序固定为：全局配置、单位类型（`TechnoType`）、面板（`CommandSet` / `Group`）、按钮（`CommandButton`）、技能（`Skill`）。

- `[General]`、`[SkillUI]`：全局规则段。
- `[TechnoType]`：单位/建筑/步兵/飞机类型段，挂载自身技能、乘客/驻军技能与 UI 面板。
- `[CommandSet]`、`[Group]`、`[CommandButton]`：面板、面板组与按钮定义（引用即注册，无需全局注册表）。
- `[SkillXxx]`：技能定义（引用即注册，无需全局注册表）。
- `[AttachEffectTypes]`：Phobos 原生附加效果注册表——凡在 `Skill.*.AttachEffects`、`SpawnAttachEffects`、`Production.AttachEffects`、`Factory.AttachEffects` 中按名字引用的 Phobos AE 段，需在 `[AttachEffectTypes]` 中登记（例如 `+=MyBuffAE`）。

配置格式约定：

```text
键=默认值 ; 作用说明；其他可用值：值=含义
<Stage> = Windup / Channel / Cast
<N>     = 1..32
空      = 不写或留空
```

## 目录

1. 全局配置（`[General]` 与 `[SkillUI]`）
2. 单位类型（`[TechnoType]`：多实例通道、驻军/乘客技能与自动 FLH 匹配）
3. 面板与组（`[CommandSet]` 与同名 `[Group]`）
4. 按钮（`[CommandButton]`）
5. 技能（`[Skill]`）
   - 5.1 基础与施法者选择
   - 5.2 目标过滤
   - 5.3 目标限制（地形、引导者、抑制者、基地节点）
   - 5.4 费用、冷却与多通道充能
   - 5.5 可用性与 Phobos AE / Group 条件
   - 5.6 三阶段管线（`Windup` / `Channel` / `Cast`）
   - 5.7 阶段效果（武器、Phobos AE、生成与地基驱赶、科技栈、工程师/间谍、归属、传送）
   - 5.8 阶段武器与 AE 目标设置（含容器槽位自动 FLH）
   - 5.9 预览（单图、Shard 链与建筑占地预览）
   - 5.10 接续（`Skill.Next`）与施法队列
   - 5.11 记录点击点（`RecordClickPoint`）与 `FireOnce`
   - 5.12 连发、光标与射程圈反馈
   - 5.13 自动施法（`AutoCast` 与 `AutoCastForAI`）
   - 5.14 `Production` 生产与待用放置模式
   - 5.15 `Factory` 工厂出厂模式（含三维高度生成与门动画）

---

## 一、全局配置（`[General]` 与 `[SkillUI]`）

### `[General]`

```ini
QueueLimit=5 ; 每个施法者施法队列的总容量（按待执行次数计，所有技能共用）；其他可用值：0=关闭施法队列；正整数=最大排队次数
DefaultPassengerSet= ; 全局默认乘客/驻军面板 CommandSet 段名列表，逗号分隔（别名：DefaultPassengerSets、UI.PassengerSet、UI.PassengerSets）；空=不启用全局默认乘客栏；其他可用值：CommandSet 段名=对所有载具与可驻军建筑自动挂载该 UI.ShowPassenger=Yes 面板
```

队列满时，若队列中已有同一技能的条目，新点击会按轮转游标覆盖该技能的下一条；若队列中没有本技能条目，则本次点击忽略。`Skill.Next` 接续同样占用该容量，剩余容量不足时截断，为 `0` 时接续链断开。

### `[SkillUI]`

```ini
UI.FocusKey=192 ; 多个本地面板并存时的循环切换虚拟键码（按下沿触发）；其他可用值：1..255（192 为 ~ 键）
UI.ButtonWidth=60 ; 全局默认按钮宽度（像素）；其他可用值：16..128
UI.ButtonHeight=48 ; 全局默认按钮高度（像素）；其他可用值：16..128
UI.Spacing=4 ; 全局默认按钮间距（像素）；其他可用值：0..32
UI.DrawBackground=Yes ; 全局默认是否绘制系统深色半透明面板底框（别名：UI.SystemBackground、UI.DefaultBackground）；其他可用值：No=默认不画系统黑底框
DefaultPassengerSet= ; 与 [General] 同义，两个段配置的乘客面板会自动合并去重
```

- 多个本地面板（`UI.IsGlobal=No`）同时激活时，默认显示 `UI.Priority` 最高的一块，按 `UI.FocusKey` 循环切换；全局面板（`UI.IsGlobal=Yes`）常驻显示，不参与循环。
- 瞄准或建筑放置预览状态下按 `ESC` 键：仅退出技能瞄准/放置预览，不会取消当前选中单位。
- 当面板开启 `UI.OverrideOriginal=Yes` 接管原版侧栏时，按 `Q` / `W` / `E` / `R` 切页热键若对应标签页上存在**已就绪（`Ready`）**的生产技能，会自动选中该就绪技能并直接进入放置/瞄准状态。

---

## 二、单位类型（`[TechnoType]`）

技能与面板均采用**引用即注册**，挂在任意步兵、载具、飞机、建筑段下：

```ini
Skills= ; 该单位自身拥有的技能段名列表，逗号分隔；支持同名重复书写（如 Skills=Salvo,Salvo）以创建多实例并行通道
UI.CommandSets= ; 该单位绑定的 CommandSet 段名列表，逗号分隔
Occupy.Skills= ; 步兵驻进可驻军建筑（如碉堡、民房）期间，动态授予该建筑的技能段名列表（支持同名重复）
Occupy.EliteSkills= ; 步兵为精英等级（含驻军期间升为精英）时，替代 Occupy.Skills 授予建筑的技能列表；留空则沿用 Occupy.Skills
Passenger.Skills= ; 单位作为乘客装入运输载具/飞机期间，动态授予该运输单位的技能段名列表（支持同名重复）
Passenger.EliteSkills= ; 乘客为精英等级（含乘载期间升为精英）时，替代 Passenger.Skills 授予运输单位的技能列表；留空则沿用 Passenger.Skills
```

### 多实例同名通道（Multi-Instance Channels）

无论是在 `Skills=` 中重复写同一个技能段名，还是多名驻军/乘客向同一建筑/载具注入同名技能：
- **同一个按钮自动叠放**：UI 上合并为同一个图标，按通道总数动态叠放可用层数，并维护多条独立并行的冷却/充能恢复通道。
- **充能/无充能统一语义**：无 `MaxCharges` 的技能每条就绪通道视为 1 层可用层数；有 `MaxCharges` 的技能将所有通道的当前充能求和显示，施法时优先占用就绪通道独立走表。

### 驻军异构射程、手控集火与容器自动 FLH 匹配

1. **打破原版驻军射程强制归一化**：每个步兵通过 `Occupy.Skills` 给建筑注入各自射程（例如动员兵射程 5、磁暴步兵射程 8、鲍里斯射程 12）的 `AutoCast` 技能后，各通道独立按自身射程索敌开火；只要建筑上存在有效的驻军技能通道，原版驻军齐射会被自动接管。
2. **复用原版手控攻击、强制攻击地面与停止（`S`）指令**：选中被驻军技能接管的建筑时，左键点击敌方目标、按住 `Ctrl` 强制攻击地面、或按 `S`（Stop）下达停止命令，都会同步驱动或中断建筑内的驻军技能通道。
3. **自动匹配开火坐标（Auto-FLH）**：当阶段武器的 `Skill.<Stage>.Weapon.FireFLH` 保持默认 `0,0,0` 时，系统按通道所属的容器槽位自动解析开火起点：
   - 可驻军建筑的驻军通道 → 自动读取建筑 `Art` 中的 `MuzzleFlash<槽位>` 像素偏移并播放枪口动画；
   - 运输载具的乘客通道或多实例通道 → 自动按槽位匹配载具的 `AlternateFLH0..N`（如战斗要塞的 5 个射击孔）；
   - 未配置上述坐标或普通通道 → 自动回退到单位主武器 FLH。

---

## 三、面板与组（`[CommandSet]` 与 `[Group]`）

段内至少包含 `UI.Buttons`、`UI.Slot1`、`UI.Layout`、`UI.Collect`、`UI.CollectTags`、`UI.ShowPassenger`、`UI.OverrideOriginal`、`UI.RevealToAll` 之一时识别为 `CommandSet`。

```ini
UI.Group= ; 面板分组 ID（不区分大小写）；空=落入默认组 THISPANELISBLESSEDBYKENOSIS；同名组汇入同一块面板，并可由同名 [Group] 段配置整组参数
UI.IsGlobal=No ; Yes=全局面板（收集当前玩家所有具备可见按钮的单位，常驻显示）；No=本地面板（仅收集当前选中单位）
UI.RevealToAll=No ; Yes=本地面板允许选中非当前玩家单位时以只读模式显示按钮、冷却与提示（不可点击施法）；全局面板无效
UI.Priority=0 ; 面板优先级，决定本地面板默认显示哪一块以及同组内哪套 Set 作为 base（大者优先）
UI.Combine=No ; Yes=将同组其余 Set 的按钮填入 base 的剩余空槽（最多 32 槽）；No=仅按 StackMode 处理
UI.StackMode=Replace ; Replace=只显示 base Set；Add=同组其余 Set 按优先级依次接在上一套最后一个按钮之后
UI.StackOffset=0,0 ; StackMode=Add 时下一套 Set 相对上一套末尾按钮的像素偏移 X,Y
UI.Buttons= ; 顺序按钮段名列表，逗号分隔
UI.Slot<N>= ; 第 N 槽（N=1..32）的候选按钮列表，按顺序取第一个未隐藏的按钮

; 动态收集器（Collector）与动态乘客栏（ShowPassenger）
UI.Collect=No ; Yes=不读自身 Buttons/SlotN，自动扫描所有已注册且命中 UI.CollectTags 的 CastSkill 按钮（按 CollectPriority 降序）
UI.CollectTags= ; Collector 匹配的标签列表，逗号分隔；空=收集全部可见 CastSkill 按钮
UI.ShowPassenger=No ; Yes=启用动态乘客/驻军踢出面板（别名 UI.ShowPassengers）：仅在单选非空运输单位或驻军建筑时显示，点击对应乘客图标即可踢出该个体

; 锚点、布局与底板外观
UI.Anchor=Screen ; Screen=屏幕固定锚点；Unit=跟随选中代表单位的屏幕坐标平移（仅本地面板有效）
UI.ScreenAnchor=BottomRight ; 屏幕锚点：TopLeft | TopRight | BottomLeft | BottomRight | TopCenter | BottomCenter | MiddleLeft
UI.X=-8 ; 水平像素偏移
UI.Y=-8 ; 垂直像素偏移
UI.Layout=Grid ; Grid=按 UI.Columns 换行网格；Horizontal=单行；Vertical=单列
UI.Columns=0 ; 每行按钮数（0=单行全排；Collector 与合并面板夹到 1..32）
UI.ButtonWidth=60 ; 按钮宽度（16..128 像素）
UI.ButtonHeight=48 ; 按钮高度（16..128 像素）
UI.Spacing=4 ; 按钮间距（0..32 像素）
UI.Background= ; 整块面板的底板 SHP 文件名（取第 0 帧，可省 .shp）；写 none 或 no 等同于关闭面板默认黑底框
UI.DrawBackground=Yes ; 未指定 UI.Background SHP 时是否绘制系统默认深色底框（别名：UI.SystemBackground、UI.DefaultBackground）；No=透明无底框
UI.Palette= ; 面板底板 SHP 调色板（可省 .pal，默认 palette.pal）
UI.Cloak=gclock2.shp ; 冷却/生产进度旋转时钟遮罩 SHP
UI.Darken=darken.shp ; 不可用/零充能变灰遮罩 SHP

; 视口裁剪滚动与原版侧栏接管（写在 Collector Set 或与 UI.Group 同名的组段上生效）
UI.MaxRows=0 ; 悬浮面板可见最大行数（0=不裁剪）
UI.MaxColumns=0 ; 悬浮面板可见最大列数（0=不裁剪）
UI.ScrollMode=None ; 鼠标滚轮滚动方向：None | Rows | Columns
UI.ScrollStep=1 ; 滚轮每格滚动的行/列数（>=1）
UI.OverrideOriginal=No ; Yes=停画原版侧栏 cameo，将该组全局面板排入原版侧栏槽位（两列排布，支持侧栏滚轮翻行与 Q/W/E/R 切页）
UI.OriginalTab=-1 ; 排入原版侧栏的目标页：0..3 | -1（跟随当前页）| STRUCTURES(0) | DEFENSES(1) | INFANTRY(2) | UNITS(3)
```

### `UI.ShowPassenger=Yes` 乘客/驻军面板特性

- **单选触发 & 事件驱动刷新**：仅在玩家单选自身拥有的非空运输载具/飞机或已驻军建筑时显示，仅随成员进出/死亡事件刷新，无每帧轮询开销。
- **固定容量锚点不漂移**：面板外接框原点按容器最大容量（`Passengers` 或 `MaxNumberOccupants`）固定计算，进出乘客不会导致面板位置跳动。
- **移动中踢出与空中跳伞**：点击某个乘客按钮会精确踢出该个体——地面载具支持移动中直接卸下；空中飞行载具（如夜鹰直升机）在半空点击直接伞降该乘客，并在落地/离舱时自动清空残留的 `Enter` 指令重置为 `Guard` 警戒任务；驻军建筑点击直接将该步兵弹出到建筑旁并同步维护 `FiringOccupantIndex` 与驻军技能通道。

---

## 四、按钮（`[CommandButton]`）

段内至少包含 `UI.Action`、`UI.Skill`、`UI.Icon`、`UI.IconPCX`、`UI.UIName`、`UI.Text`、`UI.Tags` 之一时识别为 `CommandButton`。

```ini
UI.Action=CastSkill ; 按钮动作：CastSkill=释放 UI.Skill；OpenSet=将 UI.CommandSet 压入本地面板覆盖栈；Back=弹出一层覆盖栈；Cancel=清空覆盖栈；Nothing=纯展示不响应点击
UI.Skill= ; CastSkill 绑定的技能段名
UI.CommandSet= ; OpenSet 打开的目标本地 CommandSet 段名
UI.Tags= ; 供 Collector 匹配的标签列表，逗号分隔（写了 UI.Tags 或 UI.CollectPriority 的按钮即使未被任何 Set 显式引用也会自动扫描注册）
UI.CollectPriority=0 ; Collector 面板内的排序优先级（降序，同优先级按注册顺序稳定排列）
UI.Icon= ; 按钮图标 SHP 文件名（可省 .shp，固定按 cameo.pal 绘制）
UI.IconFrame=0 ; UI.Icon 使用的帧索引
UI.IconPCX= ; 按钮图标 PCX 文件名（可省 .pcx，仅在 UI.Icon 为空时使用）

; 单按钮独立背景控制
UI.Background= ; 单个按钮独享的背景图 SHP 文件名（绘制在该按钮图标下方，可省 .shp）
UI.BackgroundFrame=0 ; 单按钮背景 SHP 的帧索引（>=0）
UI.BackgroundPalette= ; 单按钮背景 SHP 的调色板名（可省 .pal，默认 palette.pal）
UI.DrawBackground=Yes ; 是否绘制该按钮槽位默认的深色底色；No=关闭该按钮默认黑底

; 文本、热键、Phobos AE 门槛与侧栏页覆盖
UI.UIName= ; 提示文本 CSF 键名
UI.Text= ; UI.UIName 未命中时的直接文本（仍为空则回退 Skill.Name -> 按钮段名；需花费资金时自动追加价格行）
UI.Hotkey= ; 按钮快捷键（仅当前激活面板生效）：A-Z | 0-9 | F1-F12 | Space | Tab | Enter | Esc
UI.RequireAE= ; 按钮显示所需的 Phobos AttachEffectType 段名列表
UI.RequireMark= ; 按钮显示所需的 Phobos AttachEffectType Groups 分组名列表
UI.RequireMode=All ; All=全部满足；Any=满足任一
UI.OnFail=Hide ; 不满足 UI.RequireAE/RequireMark 时的行为：Hide=隐藏按钮；Disable=仍列出
UI.OverrideGoTo=-1 ; 排入原版侧栏时该按钮强制归属的标签页（优先于 Collector 与 Group 的 UI.OriginalTab）：-1 | 0..3 | STRUCTURES | DEFENSES | INFANTRY | UNITS
```

- **右键交互**：在 `Production` / `Factory` 按钮上右键执行暂停、取消排队或退还待用；在配置了 `Skill.AutoCast=Yes` 的技能按钮上右键切换自动施法开关。

---

## 五、技能（`[Skill]`）

段内至少包含 `Skill.Name`、`Skill.Type`、`Skill.Cast.AttachEffects`、`Skill.Cast.Weapon`、`Skill.Cast.Weapons` 之一时识别为技能段。

### 5.1 基础与施法者选择

```ini
Skill.Name=段名 ; 技能显示名称
Skill.Description= ; 配置备注文本
Skill.Type=Self ; 技能类型：Self=对自身立即释放；Target=点选对象或地面格；Ground=同 Target 且默认 AllowGround=Yes；Object=同 Target；Production=读条生产/待用放置；Factory=工厂读条出厂
Skill.SelectCaster=All ; 多选施法单位时的出手策略：All=全部可用单位齐放/各下一单；Nearest=仅派距离目标最近（生产/工厂则为该队列剩余工时最短）的一个单位
Skill.Range=0 ; 最大射程（格），0 或负数表示不限距离，GLOBAL 表示全图
Skill.MinRange=0 ; 最小射程（格，仅在 Skill.Range > 0 时生效；可移动单位过近时先后退）
Skill.ApproachTarget=No ; 超出射程点选对象目标时的接近方式：Yes=接近流程；No=攻击移动接近
Skill.OpportunityFire=No ; Yes=移动接近途中一旦进入射程立即施法，不等停步；No=停步后施法
Skill.SetTarget=No ; 阶段开始时是否把目标写入引擎攻击目标（仅目标类技能生效）
```

### 5.2 目标过滤（`Target` / `Ground` / `Object`）

```ini
Skill.Target.AllowGround=No ; 是否允许点空地格（Skill.Type=Ground 时默认 Yes）
Skill.Target.AllowAir=Yes ; 是否允许以空中对象为目标
Skill.Target.AllowGroundTarget=Yes ; 是否允许以地面对象为目标
Skill.UseOnSelf=No ; 点击到施法者自身时：Yes=以自身为对象目标施法；No=吞掉点击保持瞄准
Skill.Target.AffectTypes= ; 允许的目标 TechnoType ID 白名单（精确匹配大小写）
Skill.Target.NotAffectTypes= ; 禁止的目标 TechnoType ID 黑名单（优先于白名单）
Skill.Target.OnlyAffectMarks= ; 目标必须携带的 Phobos AttachEffectType Groups 白名单（命中任一即通过）
Skill.Target.NotAffectMarks= ; 目标禁止携带的 Phobos AttachEffectType Groups 黑名单
Skill.Target.AffectsOwner=Yes ; 是否允许选己方单位
Skill.Target.AffectsAllies=Yes ; 是否允许选盟友单位（设置本项会同步默认值到 AffectsOwner，单独写 AffectsOwner 以其为准）
Skill.Target.AffectsEnemies=Yes ; 是否允许选敌方单位
Skill.Target.AffectsCivilian=Yes ; 是否允许选平民/中立被动方单位
Skill.Target.AffectBuilding=Yes ; 是否允许选建筑
Skill.Target.AffectInfantry=Yes ; 是否允许选步兵
Skill.Target.AffectUnit=Yes ; 是否允许选载具
Skill.Target.AffectAircraft=Yes ; 是否允许选飞机
Skill.Versus=1,1,1,1,1,1,1,1,1,1,1 ; 11 种原版护甲（None..Special_2）开关：0=不可选，非 0=可选
Skill.Versus.<ArmorName>=1 ; Ares/Phobos 自定义护甲名开关：0=不可选，1=可选
```

### 5.3 目标限制（地形、引导者、抑制者、基地节点）

```ini
Skill.SubjectToCliffs=No ; Yes=施法者到目标格直线路径跨越悬崖时禁止施法
Skill.SubjectToWalls=No ; Yes=施法者到目标格直线路径有墙体时禁止施法
Skill.NotAffectLands= ; 禁止作为目标格的地形列表：Clear,Road,Water,Rock,Wall,Tiberium,Beach,Rough,Ice,Railroad,Tunnel,Weeds
Skill.DesignatorRange= ; 引导单位检查半径（格，不写则不检查；0=仅目标格）
Skill.Designators= ; 引导单位 TechnoType 名单
Skill.AnyDesignator=No ; Yes=任意符合阵营的存活单位均视为引导单位
Skill.Designator.Houses=owner ; 引导单位阵营：owner | allies | team | enemy | neutral
Skill.InhibitorRange= ; 抑制单位检查半径（格，不写则不检查；范围内的敌方抑制建筑须通电才生效）
Skill.Inhibitors= ; 抑制单位 TechnoType 名单
Skill.AnyInhibitor=No ; Yes=任意符合阵营的单位均视为抑制单位
Skill.Inhibitor.Houses=enemy ; 抑制单位阵营：owner | allies | team | enemy | neutral
Skill.Adjacent= ; 我方/盟友可替建 BaseNormal 基地节点邻接范围（格，不写则不检查）
```

### 5.4 费用、冷却与多通道充能

```ini
Skill.Cost.Money=0 ; 资金费用：正整数=扣钱；负整数=加钱；DYNAMIC=按产出建筑/单位造价×本阵营造价倍率动态计价（兼容别名 Skill.Cost=Dynamic）
Skill.Cost.Health=0 ; 生命费用：正整数=扣血（要求当前血量严格大于费用，不致死）；负整数=回血
Skill.Cost.Ammo=0 ; 弹药费用：正整数=扣除对应弹药并触发装填
Skill.InitialCooldown=0 ; 获得技能时的初始冷却帧数
Skill.Cooldown=0 ; 每次扣费结算后进入的冷却帧数
Skill.MaxCharges=0 ; 单通道最大充能层数（0=不启用充能，也不限制生产订单上限）
Skill.InitialCharges= ; 初始充能层数（默认等于 MaxCharges）
Skill.ChargeTime=0 ; 回复 1 点充能所需的逻辑帧数（0=不自动回复）
```

- 无前摇技能在起手进入 `Channel` 前扣费；有前摇（`Windup.Duration > 0`）技能在前摇走完后扣费（前摇被打断不扣费），且多实例通道在起手选定通道后全程锁定同一通道扣费。
- `Production` 技能在下单时按 `Upfront` / `PerStep` 扣资金，充能则在**建筑成功放置或待用（`Ready`）被下一段技能实际消费**时扣除 1 点。

### 5.5 可用性与 Phobos AE / Group 条件

```ini
Skill.Default=Available ; 兜底可用状态：Available | Disable | Hide
Skill.Prerequisite= ; 出现前置（建筑类型名或 POWER,FACTORY,BARRACKS,RADAR,TECH,PROC），不满足时强制隐藏
Skill.Prerequisite.Lists=0 ; 额外或（OR）前置组数量，配合 Skill.Prerequisite.List0..ListN 使用
Skill.PrerequisiteOverride= ; 拥有其中任一类型即跳过全部前置组
Skill.Prerequisite.Negative= ; 拥有其中任一类型即直接隐藏
Skill.RequireAE= ; 施法者必须挂载的 Phobos AttachEffectType 段名列表
Skill.RequireMark= ; 施法者必须具备的 Phobos AttachEffectType Groups 分组名列表
Skill.RequireMode=All ; All=全部具备；Any=具备任一
Skill.OnFail=Hide ; 不满足 RequireAE / RequireMark 时的表现：Hide | Disable
```

此外，`Skill.Hide.*`、`Skill.Disable.*`、`Skill.Enable.*` 三组前缀均支持以下全套条件键（判定优先级固定为：`Prerequisite` -> `Hide` -> `Disable` -> `Enable` -> `Default`）：
- `WithTech` / `WithoutTech` / `WithTechStacks` / `WithoutTechStacks`（阵营科技栈名与层数阈值）
- `WithPrerequisite` / `WithoutPrerequisite`（阵营拥有总数，含未完工与在场外）
- `WithOwnedTypes` / `WithOwnedTypesNums` / `WithoutOwnedTypes` / `WithoutOwnedTypesNums`（在场存活数量阈值）
- `WithAttachEffects` / `WithoutAttachEffects`（施法者身上的 Phobos `AttachEffectType` 名）
- `WithMarks` / `WithoutMarks`（施法者身上的 Phobos `AttachEffectType` `Groups` 名）
- `BelowVeteran` / `BelowElite`（老兵/精英等级门槛）

### 5.6 三阶段管线（`Windup` / `Channel` / `Cast`）

`<Stage>` 取 `Windup`（前摇）、`Channel`（引导）、`Cast`（释放）：

```ini
Skill.<Stage>.Duration=0 ; 阶段持续帧数（Channel 写 -1 表示无限引导）
Skill.<Stage>.SetTarget= ; 覆盖 Skill.SetTarget（Yes | No | 留空继承）
Skill.<Stage>.Seq= ; 步兵专属动作帧序列：起始帧,帧数,朝向倍数
Skill.<Stage>.StartFrame=0 ; 载具专属自定义序列帧起始帧（需配合 FramesPerFacing > 0）
Skill.<Stage>.FramesPerFacing=0 ; 载具每个朝向占用的帧数
Skill.<Stage>.Facings=0 ; 载具动作朝向数（0=取单位自身 Facings）
Skill.<Stage>.FrameRate=1 ; 每张动作帧停留的游戏帧数
Skill.<Stage>.Loop=No ; 动作是否循环播放
```

### 5.7 阶段效果（武器、Phobos AE、生成与地基驱赶、科技栈、建筑效果、归属、传送）

```ini
Skill.<Stage>.StartWeapons= ; 阶段开始时各发射一次的 WeaponType 列表
Skill.<Stage>.StartAttachEffects= ; 阶段开始时各附加一次的 Phobos AttachEffectType 列表
Skill.<Stage>.EndWeapons= ; 阶段结束时各发射一次的 WeaponType 列表
Skill.<Stage>.EndAttachEffects= ; 阶段结束时各附加一次的 Phobos AttachEffectType 列表
Skill.<Stage>.Weapons= ; 阶段内按 WeaponIntervals 触发的 WeaponType 列表
Skill.<Stage>.WeaponIntervals=0 ; 武器触发间隔帧列表（<=0 表示在阶段开始时发射一次）
Skill.<Stage>.AttachEffects= ; 阶段内按 AttachEffectIntervals 附加的 Phobos AttachEffectType 列表
Skill.<Stage>.AttachEffectIntervals=0 ; AE 附加间隔帧列表（<=0 表示在阶段开始时附加一次）
Skill.<Stage>.RemoveEffects= ; 阶段内移除的 Phobos AttachEffectType 段名或 Groups 分组名列表
Skill.<Stage>.RemoveEffectIntervals=0 ; 移除间隔帧列表（<=0 表示在阶段结束时移除一次）
Skill.<Stage>.SpawnTypes= ; 阶段内生成的 TechnoType 列表（Cast 段支持单数简写 Skill.Cast.SpawnType=）
Skill.<Stage>.SpawnIntervals=0 ; 生成间隔帧列表（<=0 表示在阶段结束时生成一次）
Skill.<Stage>.SpawnAttachEffects= ; 生成物落地后自动挂载的 Phobos AttachEffectType 列表
Skill.<Stage>.SpawnForceMissions= ; 与 SpawnTypes 对齐的初始任务列表
Skill.<Stage>.Spawn.ForceMission=None ; 默认生成物初始任务（如 Guard、AttackMove、Hunt）
Skill.<Stage>.GrantTech= ; 阶段结束时给所属阵营增加的科技名列表
Skill.<Stage>.GrantTechStacks= ; 对应增加的层数列表（默认 1）
Skill.<Stage>.RemoveTech= ; 阶段结束时给所属阵营减少的科技名列表
Skill.<Stage>.RemoveTechStacks= ; 对应减少的层数列表（默认 1）
Skill.<Stage>.BuildingEffect= ; 对目标建筑执行原版交互：EngineerCapture（友军修理/可占领建筑占领）| SpyInfiltrate（间谍渗透）
Skill.<Stage>.OwnerTransfer= ; 阶段结束改归属：ToCaster（目标归施法者）| ToTarget（施法者归目标）
Skill.<Stage>.TeleportDistance= ; 阶段开始时向目标传送（不写=不传送；-1=直达点击格；正整数=最多前进 N 格；保持空中单位飞行高度）
Skill.<Stage>.KillOccupying=No ; 生成/放置建筑时地基上有已有建筑：No=拒绝放置；Yes=直接摧毁占位建筑
Skill.<Stage>.SpawnOnTerrains=Default ; 建筑放置地形规则：Default | Amphibious | Navy | Everywhere
Skill.Cast.PlacementWaitFrames=0 ; 建筑落地前驱赶地基上己方/友军可移动单位的最大等待帧数（0=按 120 + 地基格数×3 自动计算）
```

- **地基自动驱赶**：放置或 `SpawnType` 生成建筑时，会调用引擎 `Flush_For_Placement` 并向地基上的可移动单位下发散开/让位指令，在 `PlacementWaitFrames` 窗口内一旦地基腾空即自动完成建筑落地。

### 5.8 阶段武器与 AE 目标设置

```ini
Skill.<Stage>.WeaponTargetType=Auto ; 武器打击对象：Auto | Target | Self
Skill.<Stage>.Weapon.IsOnTurret=No ; Yes=从炮塔坐标系计算 FLH；No=车体坐标系
Skill.<Stage>.Weapon.OmniFire=No ; Yes=无需等待转向目标即可施法开火
Skill.<Stage>.Weapon.FireFLH=0,0,0 ; 开火起点偏移 F,L,H（lepton）；保持 0,0,0 时自动启用容器槽位 FLH 匹配
Skill.<Stage>.Weapon.TargetFLH=0,0,0 ; 目标落点偏移 F,L,H（非零时生成临时假目标承载偏移）
Skill.<Stage>.Weapon.FireToTarget=No ; Yes=强制打击施法者当前引擎攻击目标
Skill.<Stage>.AttachEffectTargetType=Auto ; Phobos AE 附加对象：Auto（Self 给自己，Target 给目标）| Self | Target
```

### 5.9 预览（单图、Shard 链与建筑占地预览）

```ini
Skill.<Stage>.PreviewSHP= ; 单图瞄准预览 SHP（可省 .shp）
Skill.<Stage>.PreviewShards= ; 连线碎片（Shard）预览 SHP（非空时覆盖 PreviewSHP，沿原点到鼠标铺设）
Skill.<Stage>.PreviewPalette= ; 预览调色板（可省 .pal；留空使用类型调色板与所属色）
Skill.<Stage>.PreviewBuilding= ; 强制指定建筑占地绿/红格与虚影预览使用的 BuildingType（留空自动推导）
Skill.<Stage>.PreviewBuildingOnTerrains= ; 预览红绿格使用的地形模式（留空继承本段 SpawnOnTerrains）
Skill.<Stage>.PreviewSHPOpacity=75 ; SHP/单位预览半透明档位：0（不透明）| 25 | 50 | 75
Skill.<Stage>.PreviewBuildingOpacity=75 ; 建筑虚影半透明档位：0 | 25 | 50 | 75
Skill.<Stage>.PreviewLow=0 ; 起始帧索引
Skill.<Stage>.PreviewHigh=0 ; 无朝向循环播放的结束帧索引
Skill.<Stage>.PreviewFacings=1 ; 预览朝向数（1=无方向；2..128=按方向切帧）
Skill.<Stage>.PreviewAnimLength=1 ; 每个方向占用的动画帧数
Skill.<Stage>.AnimRate=1 ; 预览动画推进间隔帧数
Skill.<Stage>.PreviewShardSpacing=1 ; Shard 碎片间距（lepton）
Skill.<Stage>.PreviewOrigin=Cursor ; 预览原点：Cursor（鼠标格）| Unit（施法单位指向鼠标）| Record（记录点指向鼠标）
```

### 5.10 接续（`Skill.Next`）与施法队列

```ini
Skill.Next= ; 释放段完成或生产读条完成后接续的下一技能段名
Skill.Next.Count=1 ; 单次接续排入队列的执行次数
Skill.Next.Delay=0 ; 队首开始执行前的延迟帧数
Skill.Next.Mode=Auto ; Production 读条完成后的接续模式：Auto=立即入队执行；Ready=累积待用数（+1），再次点击生产按钮或按对应侧栏热键进入下一技能瞄准/放置
Skill.Next.Target=Keep ; 下一段目标来源：Keep=沿用本次目标；Retarget=由玩家重新瞄准选点；Self=以施法者自身为目标
Skill.Queueable=No ; Yes=点击施法作为队列指令排入施法者队列；No=立即施法
Skill.DrawIndicatorLine=No ; Yes=技能面板激活时绘制从施法者串联到当前目标与全部队列目标的绿色指示折线
```

### 5.11 记录点击点与 `FireOnce`

```ini
Skill.RecordClickPoint=No ; Yes=本次施法校验通过时记录点击的对象（实时跟随）或地面格
Skill.UseRecordedPoint=No ; Yes=取用上一次记录的点作为本次所有阶段武器的发射原点，并清空未取用记录
Skill.UseRecordedPointForRange=No ; Yes=以记录点替代施法者坐标计算射程、最小射程与射程圈圆心
Skill.FireOnce=No ; Yes=有效点击一次后无视 Shift 与 Skill.Repeat 立即退出瞄准（配合 RecordClickPoint + Next.Target=Retarget 可实现流畅的“两点一线”向量施法）
```

### 5.12 连发、光标与射程圈反馈

```ini
Skill.Repeat=No ; Yes=不按住 Shift 也保持连续瞄准/连续放置
Skill.Cursor.InRange=Attack ; 射程内光标（支持内置名、数字索引或 [MouseCursors] 自定义名）
Skill.Cursor.OutOfRange=AttackOutOfRange ; 超出射程光标
Skill.Cursor.NoCast=NoMove ; 非法目标/过近/地形阻挡光标
Skill.PreviewRange=0 ; 瞄准时在鼠标所在格中心绘制的黄色作用半径圈（格，0=不画）
Skill.RangeCircle=No ; Yes=瞄准或悬停按钮时绘制施法者红色射程圈
Skill.RangeCircle.Combine=No ; Yes=多单位射程圈重叠时自动合并外轮廓弧段，消去内部重叠圆弧
Skill.FailSound= ; 施法失败播放的音效（Voc 名）
Skill.FailEva= ; 施法失败播放的 EVA 语音（Vox 名，优先于 FailSound）
```

### 5.13 自动施法（`AutoCast`）

```ini
Skill.AutoCast=No ; Yes=启用自动施法（非生产按钮支持右键开关切换）
Skill.AutoCast.DefaultEnabled=Yes ; 单位生成时自动施法的初始开关状态
Skill.AutoCastForAI=No ; Yes=AI 控制的持有者强制开启自动施法（无需 AutoCast=Yes，且直接使用 Skill.Range 索敌）
Skill.AutoCast.Range=0 ; 自动索敌半径（格；0=回退使用 Skill.Range；负数=全图扫描）
Skill.AutoCast.Interval=15 ; 两次索敌尝试的间隔帧数
Skill.AutoCast.AffectsOwner=No ; 是否索敌己方
Skill.AutoCast.AffectsAllies=No ; 是否索敌盟友
Skill.AutoCast.AffectsEnemies=Yes ; 是否索敌敌军
Skill.AutoCast.AffectsCivilian=No ; 是否索敌平民
Skill.AutoCast.AffectTypes= ; 自动索敌类型白名单
Skill.AutoCast.NotAffectTypes= ; 自动索敌类型黑名单
Skill.AutoCast.AffectBuilding=Yes ; 是否索敌建筑
Skill.AutoCast.AffectInfantry=Yes ; 是否索敌步兵
Skill.AutoCast.AffectUnit=Yes ; 是否索敌载具
Skill.AutoCast.AffectAircraft=Yes ; 是否索敌飞机
Skill.AutoCast.OnlyAffectMarks= ; 目标必须具备的 Phobos AttachEffectType Groups（全部命中）
Skill.AutoCast.NotAffectMarks= ; 目标禁止具备的 Phobos AttachEffectType Groups（命中任一即排除）
```

### 5.14 `Production` 生产与待用放置模式

```ini
Skill.Production.Duration=0 ; 读条总帧数（写 GLOBAL 时按产出建筑全局造价与建造速度自动换算）
Skill.Production.BuildTimeMultiplier=1.0 ; 乘在总帧数上的建造时间倍率
Skill.Production.Payment=Upfront ; Upfront=下单当帧一次付清；PerStep=按读条进度逐帧扣款，资金不足时自动进入缺钱暂停并在资金恢复后自动续建
Skill.Production.Mode=Effect ; 未配置 Skill.Next 时的完成分支：Effect=立即结算本技能 Cast 段；Building=累积待用（Ready），点击按钮进入建筑网格预览放置
Skill.Production.BuildingType= ; Building 模式下放置的建筑类型（留空回退 Skill.Cast.SpawnType）
Skill.Production.AttachEffects= ; 放置成功的建筑自动挂载的 Phobos AttachEffectType 列表
Skill.QueueName= ; 同一施法者上共享 FIFO 排队通道的队列名（留空默认取本技能段名）
```

- **左键 / `Shift`+左键 / 右键**：左键优先恢复手动暂停 -> 其次消耗待用（进入放置或接续技能瞄准）-> 否则下 1 单（按住 `Shift` 一次下 5 单）；右键依次将读条转为手动暂停、取消最新排队单、取消暂停单并退钱、或退掉 1 件待用并全额退钱。

### 5.15 `Factory` 工厂出厂模式

挂在工厂建筑上，复用 `Skill.Production.Duration` / `Payment` / `QueueName` / `Cost` 读条，完成后直接在工厂指定位置生成单位并平滑送出厂：

```ini
Skill.Factory.UnitType= ; 出厂生成的非建筑单位类型名
Skill.Factory.SpawnCell=0,0 ; 相对工厂左上角格的生成格偏移 X,Y 或三维 X,Y,Height（Height 为叠加在地面上的 lepton 高度，用于基洛夫/飞行器高位出厂）
Skill.Factory.ExitFLH=0,0,0 ; 相对生成点的出厂终点偏移 F,L,H（lepton）
Skill.Factory.MoveTime=0 ; 从生成点插值移动到出厂终点的帧数（>=2 时逐帧平滑移动并临时解除占格，到点恢复占格并前往集结点）
Skill.Factory.SpawnInitialDelay=0 ; 读条完成后延迟多少帧再生成单位（延迟期间读条槽已释放，可立即开下一单）
Skill.Factory.SpawnFacing=E ; 生成朝向：N|NE|E|SE|S|SW|W|NW、0..255 数字、或 NONE/DEFAULT/-1
Skill.Factory.MoveToExit=Yes ; Yes=由工厂流程逐帧插值移动到 ExitFLH；No=仅计时不改坐标
Skill.Factory.ArcHeight=0 ; 出厂轨迹抛物线拱起高度（lepton）
Skill.Factory.ArcPeakPercent=50 ; 弧高顶点所处出厂进度百分比（1..99）
Skill.Factory.DoorTime=1 ; 工厂门动画持续帧数
Skill.Factory.Door=Auto ; 门动画组选择：Auto（同 Ground）| Ground | Air
Skill.Factory.HideIdleAnim=No ; Yes=门动画播放期间隐藏工厂自身的 IdleAnim
Skill.Factory.AttachEffects= ; 出厂单位生成时挂载的 Phobos AttachEffectType 列表
Skill.Factory.CreateAtRally=No ; Yes=若工厂设有集结点则直接在集结点生成并跳过出厂轨迹运动
Skill.Factory.CreatePointAnim= ; 读条完成当帧在 SpawnCell 地面播放一次的 AnimType
Skill.Factory.RallyPointAnim= ; 单位抵达/生成于集结点时在集结点播放一次的 AnimType
Skill.Factory.<Group>.<Layer>.Anim= ; 门动画 AnimType（<Group>=Ground|Air，<Layer>=Under|Over）
Skill.Factory.<Group>.<Layer>.AnimDamaged= ; 工厂黄/红血时的受损门动画（留空回退正常门动画）
Skill.Factory.<Group>.<Layer>.ZAdjust=0 ; 门动画 ZAdjust 偏移
Skill.Factory.<Group>.<Layer>.YSort=0 ; 门动画 YSort 排序偏移
```

---

## 六、纯 Phobos 完整示例参考

同目录下的 `samples/rulesmodstupid.ini` 提供了可直接通过 `rulesmd.ini` 的 `[#include]` 载入测试的完整纯 Phobos 配置范例，覆盖：
1. `NACNST` / `NAHAND` / `NAWEAP` 原版侧栏接管（`UI.OverrideOriginal=Yes`）与 `Production` -> `Ready` 放置链；
2. `NAWEAP` 的 `Skill.Type=Factory` 地面载具（犀牛坦克）出厂与三维高位空中飞艇（基洛夫 `SpawnCell=2,2,768`）出厂；
3. 动员兵（`E2`）`RecordClickPoint` + `UseRecordedPoint` 两点式导弹发射与 `PreviewShards` 连线预览；
4. 犀牛坦克（`HTNK`）3 充能施法队列 + `DrawIndicatorLine` 绿线、`Production` -> `Self` 召唤挂载原生 Phobos `[AttachEffectTypes]` 护甲加速增益兵、以及 `2x` 同名多实例齐射通道；
5. 全局 `UI.ShowPassenger=Yes` 乘客栏（单选防空履带车、战斗要塞、夜鹰直升机空中跳伞踢出、战斗碉堡踢出驻军）；
6. 战斗碉堡（`NABNKR`）混合驻军异构射程（射程 5 / 6 / 8 / 12）+ 自动匹配 `MuzzleFlash` 枪口 + 精英升级动态切技能 + 手控集火/强攻地面/`S` 停止；
7. 战斗要塞（`BFRT`）搭载防空步兵（`FLAKT`）通过 `Passenger.Skills` 动态扩展充能层数并按槽位自动匹配 `AlternateFLH0..4`。
