# X03-01 绘制汇编与 x64 调用链

本次盘点已对照 `modern/x64` 的 `38271309`。该版本有独立软件绘制测试和默认构建之外的整机目标 `yr_game_x64`。完整游戏绘制仍缺少四组实际调用的入口，分别负责光照调色板、战场遮罩、探照灯和体素。B 方已在本地修改地形跨度循环和旧版插值入口，等待提交。

## 现有 C++ 路径

| 原入口或范围 | 调用和数据 | 验证结果 |
| --- | --- | --- |
| [`convert.asm`](../src/ra2asm/convert.asm) 的 `BlitTransLucent50<unsigned short>::BlitForward`（`00492830`） | [`ConvertClass::Create_Blitters`](../src/convert.cpp) 初始化 16 位 `Translucent2Blitter`。原版通过虚表调用，输入为 8 位索引、16 位转换表和混合掩码，输出为 16 位画面。索引 0 保留目标像素，其余像素分别移位、掩码后相加。 | [C++ 模板](../include/blitblit.h)已提供实现。v145 编译的 `convert.obj` 定义了 x64 方法。4,096 组正长度行对照使用仓库的 x86 MASM 例程，输出逐字节一致，含四种掩码和行两侧的保护像素。 |
| [`Iso_Blit_Asm2`](../src/isoasm.asm)（`007C61CF`） | [`IsometricTileTypeClass::Draw_Tile`](../src/isotype.cpp) 的附加图块带深度路径。输入是源索引、源深度、着色查表、跨度与行距，以及 Alpha 和深度环形缓冲。输出为通过深度比较的 16 位像素与新深度。 | [`Raster::DrawIsoExtraWithDepth`](iso_extra_blit.cpp)已接入现代源码分支。独立测试通过，覆盖两张缓冲分别回绕和深度边界。调用方的现存编译问题见下文。 |
| 软件填充、透明复制、调色板映射与 Alpha/深度绘制 | [`XSurface`](../src/xsurface.cpp)、[`blit.cpp`](../src/blit.cpp)及[软件逐行填充](raster_rows.h)已使用 C++ 路径。填充接收目标地址、字节行距、宽高和像素值。透明复制和映射按源行长度处理，Alpha 与深度路径按各自缓冲宽度和地址回绕。 | `yr_raster_check` 在 x64 和 Win32 对照构建均通过，覆盖未对齐填充、负行距、透明索引、映射及跨缓冲边界。 |
| 游戏表面的矩形裁剪 | [`DSurface::Blit_From`](../src/dsurface.cpp)、`XSurface::Blit_From`、`XSurface::Prep_For_Blit`、`RLE_Blit` 调用 C++ `Blit_Clip`。它按源与目标裁剪窗同步裁剪等尺寸矩形并返回可见性。不同尺寸的输入走各自求交。 | 原版直接调用与 x64 对象文件的符号一致。`dsurface.cpp`、`xsurface.cpp`、`blit.cpp` 均可单文件编译。成对裁剪与同一表面重叠复制仍需对照。 |

原版可见表面通过 [`ddraw.cpp`](../src/ddraw.cpp) 和 `DSurface` 管理。普通表面复制走 `IDirectDrawSurface::Blt` 或 `XSurface` 的软件路径，取决于表面类型、锁定、透明和像素宽度等条件。表面的创建、呈现和失效恢复属于 X03-03。

## 完整绘制需要补齐的入口

| 工作 | 函数和实际调用者 | 输入、输出与对照重点 |
| --- | --- | --- |
| X03-02a 光照调色板 | [`LightConvertClass::Apply_Tint`](../src/lightcon.cpp) 调用 `Adjust_Color_555`、`Adjust_Color_556`、`Adjust_Color_565`、`Adjust_Color_655`，分别位于 `007DE53A`、`007DE87A`、`007DE200`、`007DEBBA`。 | 每次以 256 色 RGB 调色板、遮罩、四个 16.16 系数生成一行 16 位查表。索引 0 写零。按颜色布局核对遮罩两支、舍入、饱和及不同亮度，比较 x86 的标量、CMOV 和 MMX 输出后再选定 x64 实现。 |
| 地形绘制调用方，B 方已有本地修正 | [`IsometricTileTypeClass::Draw_Tile`](../src/isotype.cpp) 中，跨度表第二段循环沿用了前一段 `for` 的变量 `i`。 | v145 以 C2065 拒绝这段代码。在临时源码副本给第二段循环独立声明变量后，`isotype.obj` 成功生成，只依赖 C++ 的 `DrawIsoExtraWithDepth`。B 方修正合入后，绘制对照覆盖基础菱形四边裁剪、附加块深度相等和两张缓冲回绕。 |
| X03-02c 战争迷雾与黑幕 | [`CellClass::Draw_Shroud_Or_Fog_Shape`](../src/ra2asm/cell.asm)（`0047EFE0`）由 [`CellClass::Draw_Shroud_And_Fog`](../src/cell.cpp) 调用。战场的全量绘制和局部重绘均有上游调用。 | 输入是屏幕原点、裁剪范围和帧序号，从 `SHROUD.SHP` 或 `FOG.SHP` 读取 8 位像素并写入 16 位 Alpha 缓冲。`0xFE` 保留原值。可参考同文件 C++ 的 `Draw_Fog_Shape`，核对帧偏移、剔除边界、部分覆盖和环形回绕。 |
| X03-02d 探照灯 | [`SpotLightClass::Draw_It`](../src/ovrlight.cpp) 调用 `Brighten_Color_555`、`Brighten_Color_556`、`Brighten_Color_565`、`Brighten_Color_655`，以及四个同布局的 `MMX_Brighten_Color_*`。八个入口都在 [`winasm.asm`](../src/winasm.asm)。 | 输入是 8 位增亮图、16 位目标、两侧字节行距、裁剪后的宽高和可选的 65,536 项颜色表。输出为原位增亮的目标像素。覆盖零亮度、颜色饱和、行尾和独立行距，先确认标量与 MMX 舍入差异。 |
| X03-02e 体素普通与反向绘制 | [`VoxelLibrary::Render_Object`](../src/voxlib.cpp) 通过 `VoxelDrawFunctions` 的索引 0、1、4、5、8、9、12、13 间接引用六个 `Draw_Voxel_*_ASM`。索引从方向、深度、灯光和法线计算，使用前 16 项。 | 每个函数接收体素尺寸、RLE 偏移、步长和定点变换，读取法线/调色表并写入体素绘制缓冲。后 16 项已有对应 C++ 绘制器，x64 应在编译期使用它们，避免前半张表残留汇编符号。逐一对照普通和逆向三组绘制器，以及原有的深度变体。 |
| X03-02f 矩形裁剪和软件复制回归 | 现有 `Blit_Clip` 及 `Bit_Blit` 软件入口。 | 验证空矩形、恰好触边、非零裁剪窗原点、未对齐缓冲和同表面正反方向重叠。还需核对 `DSurface` 降级到软件的短重载时，显式源与目标裁剪窗的处理。 |

体素的六个原版汇编指针分别位于 `007DF7C0`、`007DF8C0`、`007DF9C0`、`007DFAE0`、`007DFC00`、`007DFD00`。原版 `VoxelDrawFunctions` 表位于 `00846840`。`Draw_Voxel_Regular_UNUSED_ASM` 和 `Draw_Voxel_Reverse_UNUSED_ASM` 不在该表中，未找到其他调用。

## 原版对照与条件路径

| 原入口 | 核对结果与处理 |
| --- | --- |
| [`Clip_Rect` 与 `Confine_Rect`](../src/cliprect.asm)（`007C5DB0`、`007C5E7E`） | 这两个函数分别按窗口宽高裁剪或平移一个矩形，返回裁剪、拒绝或位移状态。源码及所查原版直接跳转、调用和对齐函数指针均未找到调用者。维持原版对照，游戏表面继续测试现有的成对裁剪接口。 |
| [`Iso_Blit_Asm1`](../src/ra2asm/isoasm.asm)（`007C60C0`） | 原版图块菱形跨度的汇编例程。未找到引用该入口的现代调用或所查原版引用。当前基础图块由 `Draw_Tile` 内的 C++ 跨度循环绘制。 |
| [`Asm_Ripple_Deform_Points`](../src/smartdeform_.asm)（`007C6620`） | 原例程根据起点、方向和强制标志调整地形高度网格，仅发现自己的递归引用。`Deform_Cell` 和 `Deform_Cell_RMG` 实际调用 [`Ripple_Deform_Points`](../src/smartdeform.cpp)，此处记录为地图地形计算。 |
| `Asm_Interpolate`、`Asm_Interpolate_Line_Double`、`Asm_Interpolate_Line_Interpolate` | [`Interpolate_2X_Scale`](../src/interpal.cpp) 按 `CopyType` 调这三项，以 8 位源图、调色板插值表、行数和行宽生成两倍输出。单行及行间辅助都在第三项内部。所查原版和源码都未找到该包装器的上游调用。完整游戏目标包含该源文件，B 方已在本地实现三项 x64 替代。 |
| [`fastmathtab.asm`](../src/asmdata/fastmathtab.asm) | 供 [`fastmath.cpp`](../src/fastmath.cpp) 读取的五张 32 位数据表。B 方已在 `8d11c932` 接入 [x64 数据表构建](fastmath_tables.cmake)，保留原始位模式。 |

音视频相关 VQA 绘制和解码由 B 方维护。X04 的整机链接和启动及 X05 的遭遇战验收也由 B 方负责。A 方可先做独立像素对照，完整画面的桥梁、斜崖、迷雾和全屏恢复测试依赖 B 方提供可运行的 x64 游戏。

## 验证记录

- 依据源码、[`data/functions.csv`](../data/functions.csv) 和 [`data/progress.csv`](../data/progress.csv) 对照原版指令与数据引用。使用的本地 `gamemd.exe` SHA-256 为 `7cd005d263fde203d9c84548200a057a8df61d724da3c6bd1e521eeb61cd0747`。扫描按已知函数边界检查相对 `CALL/JMP` 并检查对齐的数据指针。
- v145 x64 单文件编译覆盖 13 个相关翻译单元，12 个直接通过。`isotype.cpp` 通过上述临时作用域修正后编译。`dumpbin /symbols` 核对了光照、遮罩、探照灯和体素的未解析引用。目标文件编译通过仅表明该翻译单元可编译。
- 现有软件绘制回归通过。和仓库 x86 汇编对照的 4,096 条 50% 混合行包括 1 到 63 像素的正长度范围。这个结果覆盖逐行内核，整场景仍需对照。
