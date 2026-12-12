# X03-01 绘制汇编与 x64 调用链

初次盘点基线是 `38271309`。工程有独立软件绘制测试和默认构建之外的整机目标 `yr_game_x64`。光照调色板、战场遮罩、探照灯和体素的绘制入口均已接入 x64。

## DX11-09 的 x64 显卡选择

窗口首次启动和设备丢失后重建时，呈现器按 DXGI 的高性能顺序选择硬件。双显卡机器优先用独显绘制，显示器可以接在集显上。单独设置环境变量 `YR_X64_GPU_PREFERENCE=power-saving` 可按节能顺序选择硬件。开启 `YR_X64_STARTUP_TRACE` 后，日志的 `DX11 adapter` 行记录实际创建设备的型号、厂商与设备编号、特性级别。

每次创建设备时按需枚举到首个可以建立完整交换链的硬件适配器，跳过软件和远程适配器。只看默认设备无法区分混合显卡，也不能处理第一块卡不可用的情况。旧版 DXGI 或枚举失败时使用系统默认硬件，只有允许软件设备时才再尝试 WARP。帧循环不枚举显卡。`dx11_hardware` 在同一窗口分别校验高性能和节能设备的 LUID，`dx11_warp` 验证明确指定的软件设备。

## DX11-09 的战场对象

静态地物在 `Tactical::Render_Terrain` 的瓦片层提交 SHP 本体和影子，动态地物在 `Draw_Objects` 的可见对象分支提交。沿用原有遮雾检查、裁剪和绘制顺序，不新增对象遍历。运行 [战场对象检查](display/check/check_battlefield_anim.ps1) 时传入 `-Fixture terrain_sprite_check`，可对照静态、动态、滚动裁剪和表面锁引起的重放，逐像素核对颜色与深度。

半透明 SHP 支持 25%、50%、75% 三档混合，各有深度只读和深度读写两个分支。光照查表后按原混合掩码先截断再相加。原有队列回放和着色器采用相同的 RGB565 整数计算。启用提交日志时在原有统计遍历中计入末列 `blend`。默认战场动画检查覆盖六条路径，裁剪测试另外覆盖带符号深度和环形缓冲。

烟雾等 SHP 粒子在原有可见性与画质判定后直接提交，不遍历粒子集合。战场动画检查覆盖不透明和三档半透明的叠层顺序、深度与光照，以及不适合提交的表面。点和线类粒子另走原路径。

建筑附属动画在原可见性判断之后和普通动画共用同一条命令队列，避免额外遍历和重排。战场动画检查分别验证独立光照、阴影、半透明、雾中隐藏及软件回放，未覆盖护盾和目标标记染色。

二维飞行物在既有图层和可见性检查后随本体提交阴影，无需额外对象搜索。战场对象脚本的 `-Fixture airborne_sprite_check` 检查空中与地面层、透明索引、遮挡、裁剪、调色板及强制回放。体素机身不走此入口。

点粒子在已有可见性检查后提交插值颜色和深度值。着色器按命令顺序读取当前深度与 Alpha，比较通过才调制并写入 RGB565，不改深度。每个可见点一条命令、一行元数据，无额外粒子扫描。战场对象检查覆盖光照为 0、1、126、127、255、等深、前景遮挡和重放。呈现器检查还覆盖跨线程边界的粒子与探照灯叠加顺序。

地表覆盖物在已有 `Render_Overlays` 遍历中提交本体和投影。战场对象脚本的 `-Fixture overlay_sprite_check` 以实际图层顺序核对全量、局部脏区、滚动、等深投影和拷贝后回放。

战场合成表面的位图文字按原字序和裁剪范围提交。每个可见字形只复制首末有效字节间的字模，并逐行记录偏移与首位。字模可能就地重写，逐像素展开会额外占用内存。着色器从高位开始按掩码写入 RGB565，不改深度。表面冲突时仅回放相关区域。独立检查 `-Fixture glyph_mask_check` 覆盖制表位、缺字、变色、裁剪、字模复用及回退。日志末尾的 `spark` 和 `glyph` 列分别统计点和字形，阴影依据实际模式计数。

悬崖投影在原地形阴影遍历中使用同一条队列。覆盖物检查用合成图块调用实际 `Draw_Shadow_Caster` 入口，比较阴影颜色、等深重复、脏区、滚动和回放，不额外扫描地图。

## DX11-09 的窗口光标

窗口光标在场景合成后绘制。鼠标互斥量保护当前 SHP 帧、热点和调色板，上传结束即不再持有源指针。移动、隐藏、焦点和动画变化只请求呈现，不使战场失效。原版紧密排列的光标帧每次上传可见帧索引及 512 字节调色板，因为它们可能在原址变化。索引贴图按需扩容并随设备重建。像素着色器只覆盖裁剪后的光标区域，沿用窗口的像素中心映射，避免读写场景及侧栏的背景副本。压缩帧不作为裸索引读取。

呈现器的 `dx11_cursor_*` 检查覆盖不同特性级别、非整数缩放和黑边。战场对象脚本的 `-Fixture game_cursor_check` 在消息窗口中比较实际鼠标类的热点、隐藏计数、失焦、调色板原址变化、侧栏和换面行为。

## x64 场景绘制

支持 D3D 特性级别 11.0 的硬件默认启用精灵和地形队列。直接启动游戏即可。做分层对照时可在启动前设置 `YR_X64_GPU_SPRITES=0` 或 `YR_X64_GPU_TERRAIN=0` 单独关闭一层，设为 `1` 显式启用。符合条件的战场精灵、TMP 菱形及其附加图按绘制顺序合成。CPU 仍生成底图、侧栏和部分深度、Alpha 数据。扭曲等需要读取邻近像素的效果、表面访问冲突或提交失败时，CPU 按需重放相关命令。正常合成无需从 GPU 读回画面。窗口在释放表面锁后才调用 `Present`。

- **场景更新**　[呈现入口](game/gpu_sprite_batch.cpp)把 RGB565、深度、Alpha 三个 16 位平面交给 [DX11 计算着色器](display/dx11_sprite_raster.cpp)。每个线程在处理命令前恢复自己负责的最多 16 个像素，包括没有绘制命令的区域。颜色和深度在 GPU 合并。三张 R16_UINT 纹理按设备和尺寸复用，更新时完整上传三个平面，每像素共 6 字节。已有画面可直接重绘。另设底图更新标志，在成功取得表面时才消费，避免最小化或取帧重试丢失更新。旧的打包输入仍可用于独立对照。
- **环形缓冲**　每次发布场景时，CPU 按行保留深度和 Alpha 快照。两块缓冲的回绕起点可以不同。每行每个平面最多复制两段连续内存，覆盖战术区域及精灵特殊偏移。异步呈现与冲突回放需要稳定的快照，原始环形缓冲会随滚动改写。普通帧不再在 CPU 上按像素合并颜色和深度，也无需逐像素比较可见表面。
- **体素缓存**　[VXL 投影](display/dx11_voxel_raster.cpp)每批最多 64 层。模型地址可能复用，每层按长度和四处采样筛选最多 256 项，再逐字节核对候选快照。仅比较指针会误命中，直接计算完整哈希仍需扫描模型。内容不匹配时复制并上传新模型，按最近使用顺序淘汰旧项。CPU 快照与 GPU 模型数据各限 64 MiB。光照表按需独立更新，设备更换后重建缓存，分配失败时回退。

**复测**　在 VS2026/v145 x64 环境中分别配置和构建 [呈现器](display/check)、[窗口](display/window_check)及[地形](terrain/check)的独立 CMake 工程，地形需提供 `TIBSUN_CODE_DIR`。对各构建目录执行 `ctest --test-dir <构建目录> -C Release --output-on-failure`。根工程另有 `voxel_projection_hardware` 和 `voxel_projection_warp`。整机 Release 链接后运行 [check_battlefield_anim.ps1](display/check/check_battlefield_anim.ps1) 并传入 `-BuildDirectory` 和 `-OutputDirectory`。WARP 仅供软件设备对照，硬件项退出码 77 表示跳过。

## 现有 C++ 路径

| 原入口或范围 | 调用和数据 | 验证结果 |
| --- | --- | --- |
| X03-02a 光照调色板 | [`LightConvertClass::Apply_Tint`](../src/lightcon.cpp) 调用四种像素格式的 `Adjust_Color_*`。[`palette_tint.cpp`](palette_tint.cpp) 提供同名 x64 入口，由游戏目标链接使用。索引 0 输出透明色，遮罩决定使用 RGB 系数或亮度系数。 | 四种格式各 4,096 行逐字节对照 x86 MASM。x64 输出分别等同于原 MMX 和原标量路径，原标量与 CMOV 输出相同。回归测试覆盖舍入差异、通道饱和、首末索引和目标行边界。 |
| X03-02c 战争迷雾与黑幕 | [`CellClass::Draw_Shroud_Or_Fog_Shape`](game/shroud.cpp) 保留 `0047EFE0` 的资源选择，由 [`Draw_Shroud_And_Fog`](../src/cell.cpp) 调用。全量绘制与局部重绘共享 [x64 写入内核](shroud_blit.cpp)，按帧偏移裁剪并将 8 位像素写入 16 位 Alpha 缓冲，`0xFE` 保留原值。 | 16,384 组裁剪、帧和滚动位置与 [x86 MASM](../src/ra2asm/cell.asm) 的完整缓冲逐字节一致。专项测试覆盖横向跨环、换行回绕及空交集和缺失像素数据。 |
| X03-02d 探照灯 | [`SpotLightClass::Draw_It`](../src/ovrlight.cpp) 链接 [八个 x64 增亮入口](spotlight_brighten.cpp)。原入口按独立字节行距读取 8 位亮度并就地更新 16 位画面。四色查表路径保留原版计算，包括 RGB556、RGB655 的 MMX 绿色打包差异。 | 四种格式各自的标量和查表路径覆盖全部 65,536 个像素值和 256 档亮度，与 [x86 MASM](../src/winasm.asm) 逐字节一致。另比对了 2,048 组独立行距、非对齐偏移和正反行向的矩形。 |
| X03-02e 体素绘制 | [`VoxelLibrary::Render_Object`](../src/voxlib.cpp) 的原调度表通过六个同名入口链接 [x64 绘制器](voxel_raster.cpp)。保留正反向遍历、单字节颜色和双字节颜色/法线、定点坐标的进位及单像素写入。带深度的入口继续使用现有 C++ 绘制器。 | 用 1,054 个 VXL 层和去掉法线的对应测试数据遍历实际调度表的 16 个槽位。16,864 次绘制的画面、深度及投影状态与 x86 对照逐字节一致。专项测试还覆盖空列、截断跨度和亮度表边界。 |
| X03-02b 地形跨度调用方 | B 方在 `05bb7072` 修复 [`IsometricTileTypeClass::Draw_Tile`](../src/isotype.cpp) 第二段跨度循环的变量作用域。 | 仍待结合完整场景对照基础菱形四边裁剪、附加块深度相等和两张缓冲回绕。 |
| [`convert.asm`](../src/ra2asm/convert.asm) 的 `BlitTransLucent50<unsigned short>::BlitForward`（`00492830`） | [`ConvertClass::Create_Blitters`](../src/convert.cpp) 初始化 16 位 `Translucent2Blitter`。原版通过虚表调用，输入为 8 位索引、16 位转换表和混合掩码，输出为 16 位画面。索引 0 保留目标像素，其余像素分别移位、掩码后相加。 | [C++ 模板](../include/blitblit.h)已提供实现。v145 编译的 `convert.obj` 定义了 x64 方法。4,096 组正长度行对照使用仓库的 x86 MASM 例程，输出逐字节一致，含四种掩码和行两侧的保护像素。 |
| [`Iso_Blit_Asm2`](../src/isoasm.asm)（`007C61CF`） | [`IsometricTileTypeClass::Draw_Tile`](../src/isotype.cpp) 的附加图块带深度路径。输入是源索引、源深度、着色查表、跨度与行距，以及 Alpha 和深度环形缓冲。输出为通过深度比较的 16 位像素与新深度。 | [`Raster::DrawIsoExtraWithDepth`](iso_extra_blit.cpp)已接入现代源码分支。独立测试覆盖两张缓冲分别回绕和深度边界。 |
| 软件填充、透明复制、调色板映射与 Alpha/深度绘制 | [`XSurface`](../src/xsurface.cpp)、[`blit.cpp`](../src/blit.cpp)及[软件逐行填充](raster_rows.h)已使用 C++ 路径。填充接收目标地址、字节行距、宽高和像素值。透明复制和映射按源行长度处理，Alpha 与深度路径按各自缓冲宽度和地址回绕。 | `yr_raster_check` 在 x64 和 Win32 对照构建均通过，覆盖未对齐填充、负行距、透明索引、映射及跨缓冲边界。 |
| X03-02f 矩形裁剪与软件复制 | [`XSurface::Prep_For_Blit`](../src/xsurface.cpp) 在 x64 中保留原裁剪窗口的坐标原点，并将同一像素范围裁入两端表面。[`DSurface::Blit_From`](../src/dsurface.cpp) 转入软件路径时传递两侧窗口。同一表面按实际位置选择行方向，[透明复制](../include/blitblit.h)在需要时从行尾开始。 | 8,192 组原点为零的拷贝在 Win32 和 x64 均与源像素快照一致。x64 额外通过 8,192 组窗口偏移与重叠对照。专项验证覆盖空区域、边界像素、非对齐缓冲、正负行距及 8 位到 16 位的逐行转换。用内存目标通过真实 `DSurface::Blit_From` 验证了软件回退。 |

原版可见表面通过 [`ddraw.cpp`](../src/ddraw.cpp) 和 `DSurface` 管理。普通表面复制走 `IDirectDrawSurface::Blt` 或 `XSurface` 的软件路径，取决于表面类型、锁定、透明和像素宽度等条件。

X03-03a 已迁移 [`DSurface` 的 x64 访问与恢复流程](../src/dsurface.cpp)。重复获取像素地址共用一次 DirectDraw 锁，GDI 设备上下文在像素锁释放后才能获取。表面丢失时，等待现有访问释放再恢复，随后重新读取行距和像素格式。模拟了锁持有期间表面丢失、恢复失败重试、GDI 句柄不匹配及源表面丢失。系统 DirectDraw 的 RGB565 离屏表面通过了像素读写和复制测试。全屏呈现和真实焦点切换仍待整机验证。

X03-03b 已迁移 [x64 DirectDraw 设备](../src/ddraw.cpp)和[主表面的创建与释放](../src/dsurface.cpp)。设备在协作级别设置成功后才登记。主表面、请求的后备缓冲及窗口裁剪器全部就绪后才供调用方使用。切换分辨率后主表面创建失败时，[显示设置](../src/mainopt.cpp)恢复旧模式及主表面。离开独占模式时释放调色板、恢复桌面模式再释放设备。故障注入覆盖创建失败、重复初始化及清理后的重试。系统 DirectDraw 的窗口主表面、裁剪器及离屏表面通过三轮创建和释放。

X03-03c 将 [x64 窗口绘制表面](../src/dsurface.cpp)接到 24 位和 32 位桌面。游戏继续以 RGB565 绘制地图、菜单、鼠标和影片，[窗口绘制](../src/winstub.cpp)通过 GDI 将更新区域复制进客户区。窗口移动时游戏绘制始终使用客户区坐标，软件鼠标单独更新它覆盖的矩形。已用 32 位桌面验证 RGB565 原色、裁剪、子控件区域及最小化恢复后的重绘。

体素的六个原版汇编指针分别位于 `007DF7C0`、`007DF8C0`、`007DF9C0`、`007DFAE0`、`007DFC00`、`007DFD00`。原版 `VoxelDrawFunctions` 表位于 `00846840`。`Draw_Voxel_Regular_UNUSED_ASM` 和 `Draw_Voxel_Reverse_UNUSED_ASM` 不在该表中，未找到其他调用。

## 原版对照与条件路径

| 原入口 | 核对结果与处理 |
| --- | --- |
| [`Clip_Rect` 与 `Confine_Rect`](../src/cliprect.asm)（`007C5DB0`、`007C5E7E`） | 这两个函数分别按窗口宽高裁剪或平移一个矩形，返回裁剪、拒绝或位移状态。源码及所查原版直接跳转、调用和对齐函数指针均未找到调用者。DirectDraw 与 RLE 路径仍调用 C++ `Blit_Clip`。 |
| [`Iso_Blit_Asm1`](../src/ra2asm/isoasm.asm)（`007C60C0`） | 原版图块菱形跨度的汇编例程。未找到引用该入口的现代调用或所查原版引用。当前基础图块由 `Draw_Tile` 内的 C++ 跨度循环绘制。 |
| [`Asm_Ripple_Deform_Points`](../src/smartdeform_.asm)（`007C6620`） | 原例程根据起点、方向和强制标志调整地形高度网格，仅发现自己的递归引用。`Deform_Cell` 和 `Deform_Cell_RMG` 实际调用 [`Ripple_Deform_Points`](../src/smartdeform.cpp)，此处记录为地图地形计算。 |
| `Asm_Interpolate`、`Asm_Interpolate_Line_Double`、`Asm_Interpolate_Line_Interpolate` | [`Interpolate_2X_Scale`](../src/interpal.cpp) 按 `CopyType` 选择处理方式，以 8 位源图、调色板插值表、行数和行宽生成两倍输出。所查原版和源码都未找到该包装器的上游调用。完整游戏目标包含该源文件，B 方已在 `ce230928` 接入 [x64 实现](palette_scale.cpp)。 |
| [`fastmathtab.asm`](../src/asmdata/fastmathtab.asm) | 供 [`fastmath.cpp`](../src/fastmath.cpp) 读取的五张 32 位数据表。B 方已在 `8d11c932` 接入 [x64 数据表构建](fastmath_tables.cmake)，保留原始位模式。 |

音视频相关 VQA 绘制和解码由 B 方维护。X04 的整机链接和启动及 X05 的遭遇战验收也由 B 方负责。A 方可先做独立像素对照，完整画面的桥梁、斜崖、迷雾和全屏恢复测试依赖 B 方提供可运行的 x64 游戏。

## 验证记录

- 依据源码、[`data/functions.csv`](../data/functions.csv) 和 [`data/progress.csv`](../data/progress.csv) 对照原版指令与数据引用。使用的本地 `gamemd.exe` SHA-256 为 `7cd005d263fde203d9c84548200a057a8df61d724da3c6bd1e521eeb61cd0747`。扫描按已知函数边界检查相对 `CALL/JMP` 并检查对齐的数据指针。
- v145 x64 单文件编译覆盖 13 个相关翻译单元，12 个直接通过。`isotype.cpp` 通过上述临时作用域修正后编译。`dumpbin /symbols` 核对了光照、遮罩、探照灯和体素的未解析引用。目标文件编译通过仅表明该翻译单元可编译。
- 现有软件绘制回归通过。和仓库 x86 汇编对照的 4,096 条 50% 混合行包括 1 到 63 像素的正长度范围。这个结果覆盖逐行内核，整场景仍需对照。
