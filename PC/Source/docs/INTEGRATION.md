# 原生接入和项目适配

## Persona 状态契约

`persona_ui` 是 C++20 静态库（`projects/persona/native/model.cpp`、`view.cpp`）。`Controller` 持有位置、焦点、按压、菜单页、灵动岛、滚动和瞬态动画；`Painter` 按 `UiState` 与控制器画 `ImDrawList`；`mock.cpp` 是独立样例拥有的设置、模拟指标、冷却和音乐。模块没有联网、宿主地址、内存读写或设备接口。

- `UiState`：外部拥有的快照。`UiState::defaults()` 提供初值，`set(Field, int)` 校验范围；播放器、指标、曲目和技能由适配层维护。传入前保证轨道 `0..4`、主题 `0..3`、有效时长，避免绕过 `set` 直接写无效枚举。
- `UiAction`：带 `ActionKind`、稳定机器 ID、`Field`（适用时）、类型化 `Value` 和拖拽补充数据。接入用枚举和 ID，不要按文案或控件在屏幕上的位置解析。输入顺序是 `Controller::update()` 返回的顺序。
- `Painter`：装载许可允许的本地资源，`AssetLoader::image` 接收本地路径并返回 `ImTextureID`、宽高。资源与 ImGui context 都要比 Painter 活得更久。当前字体上传按独立 context 初始化，使用共用 context 时在应用构建字体图集之前创建 Painter；不在另一个应用已经建立的共享图集上动态初始化此样例。
- `Frame`：逻辑坐标、单调毫秒、鼠标键/边缘、滚轮和键盘；`moved` 表示本输入批确有指针移动，不等于按住、滚轮或松手附带的位置。Win32 入口使用实际 `ImGui_ImplWin32`，回放入口使用 `io.Add*Event()`。Persona 菜单滑杆按下当次发 `ActionKind::Set`，捕获中的连续移动在下一次 `update` 开头发；应用按返回顺序更新外部快照，再调用 `sync` 和 `draw`。不要根据旧值逐帧合成新的 move，也不要把未授权的数据接到 Mock。

核心调用顺序（参见已构建的 `Mock::frame`）：

```cpp
// Create once with the owning ImGui context active. The host owns both objects.
persona::Controller controller;
persona::Painter painter(asset_loader, assets);
persona::UiState state = persona::UiState::defaults();

// Exactly once per rendered ImGui update, on the same UI thread:
for (const persona::UiAction& action : controller.update(input, state)) {
    // Implement apply in the external adapter, and log action before applying it.
    apply(action, state);
}
controller.sync(state, painter.compact_lyric_advance(state)); // same fonts for drawing and hit geometry
painter.draw(draw_list, input.size, controller, state);
```

不要把多个收集到的输入事件分别当作同一个渲染 tick 多次调用 `update`；输入事件先由宿主适配层按 `Frame` 合并。音乐岛尺寸曲线在展开/收起动作后的下一次 `update` 起计，动作仍在该输入帧返回。这依赖单调的宿主帧时间，但不预设 60 Hz。

音乐拖动用 `SeekBegin`（`double`，按下时的预览秒数）开始捕获；后续实际移动用 `SeekPreview`（`double`，下一次 `update` 发布），不要在应用层把预览秒数写成播放器的已提交位置。`SeekCommit`（`double`）在释放时应用释放点按当前进度条矩形换算的秒数；滚轮在下一次 `update` 提交，进度条已聚焦的普通键盘操作即时提交。`SeekCancel` 丢弃预览，不改已提交位置；切 App、收起时必须不再接受旧释放。动作依返回顺序交给适配层。源 HTML 媒体的真实播放时钟、淡入淡出和同时输入不同设备的组合未在独立 Mock 上验收。

例如 `Set + Field::Box + true` 更新宿主配置，但不让 Controller 写宿主；`Cooldown` 中 `index` 是虚拟行号，`value` 为技能序号。应用不得把原型选项误接成自动控制或真实业务行为。真实宿主的输入焦点、图像权属、平台后端、时间与动作处理需单独测试。模块中的 `GameScene` 背景目前用于独立预览；集成宿主应先明确谁负责背景和透明合成。

独立 Persona 宿主在 D3D11 端使用 4× MSAA 后 resolve 到原尺寸，`persona_ui` 不创建渲染目标。其他宿主自行决定如何给多边形裁切边提供像素覆盖，并重新验收；源多边形的无缝填充不依赖这个 D3D11 设置。

封面是远小于源图片尺寸显示的不透明素材，Painter 使用 `AssetLoader::minified_image` 请求适合缩小的采样。旧 loader 默认回落到 `image`，仍可编译运行；要达到独立样例的效果，宿主须生成 mip 链并允许在这些素材上选用相应 LOD。D3D11 独立宿主用三线性取样，字体图集和背景仍为单级；`run.json` 的 `environment.minification_filter` 记录该路径是否启用。MSAA 只负责几何覆盖，不能替代贴图预过滤。

## 工作台项目合同

`project.json`：`schema/id`、逻辑 `viewport` 和 `dpr`、比较 `region`、`source`、共同 `initial` 输入脚本、`browser` 与 `native`。相对路径按该 JSON 所在处解析。项目源码可以是只读导出。`native` 自定义 `exe/design/assets`。新项目参考 `projects/signal/project.json`，无需在 Python 核心加入项目 ID。浏览器 `entry` 支持独立 HTML 测试样例；生产参考用 `url`、可选 `deployment` 响应头锁和允许的资源域名。固定 `network_hosts` 只列所需资源域；正式获取拒绝导航到其他 URL，且只使用 GET/HEAD。

- 场景：逐帧一个原语，帧号必须升序。坐标是工作台逻辑坐标，对原版为 CSS px；原生输入乘 DPR 到 framebuffer px，再由拥有该 framebuffer 的输入适配除回逻辑坐标。无分别寻找目标。选区也在同一空间。正式比较前对资源、视口、DPR 和原版版本做基准检查；不要把浏览器整个桌面当作证据。
- 时钟：浏览器先设虚拟时钟，用 Chromium `BeginFrame` 取当前合成 PNG；各自记录计划、输入收件、执行时钟、rAF 与采集返回。`clock_from_navigation` 在打开参考前把空白页的虚拟单调时钟推进到下一个 100 µs 边界；实际场景用计划差额驱动预算，`performance.now()` 只作核对。浏览器和原生在预热/初态/场景交接处沿用旧段下一个 tick，再从该点生成新段的相对计划；绝对时钟不同不影响同计划的相对帧。`trace.jsonl` 分列 `planned_ms` / `execution_ms` / `sample_ms` / `dispatch.received_ms`，不能互相代替。参考运行使用不同浏览器标志/配置身份或执行时钟模式时，比较不能生成通过结论。Native 的 `received_ms` 是宿主执行该逻辑帧的时间，另记实际壁钟收件及读回时间。DOM 到应用状态和 GPU readback 类型不同；日志保留原始事件以便分别审计。
- 可观测字段：简单项目用 `browser.observe`（选择器、属性、类型）；复杂项目可用项目自有的 `browser.observer` JS 只读函数和 `shared_fields`。`observe()` 返回按稳定 ID 的快照；`target(el,id)` 只给真实事件标注；`inspect()` 只记录诊断。不要用 observer 写状态、读私有业务对象或补动画。比较快照增删/改变及所在帧，同一帧内多个快照变更不是回调顺序；同为浏览器输入则另比可信原始事件顺序。C++ `ui_action` 原始日志保留在 `trace.jsonl`。
- Native 预览协议：临时复制并子进程启动配置 EXE；参数 `--pipe --design --assets --width --height --dpr --capture-dir`。stdout 第一行 JSON `{ "ready": true, ... }`，然后处理 `observe`/`inspect`/`quit` 和单行 `frame <global-index> <planned-ms> <snap:0|1> <primitive> [physical x/y ...]`。每次一次 JSON ack（`frame/time_ms/received_wall_ms/sample_wall_ms/state/events`）；有 `snap` 时先写独立目录下 `<global-index:06>.png`。进程只运行绑定的预览，不收全局输入，不读取外部设备。
- `serve` 和 `view` 只监听 `127.0.0.1`。这是单用户本机工具；不暴露端口、不将不信任的项目配置当脚本运行、不上传源码和证据。保存出错后保留目录修复，再换新的输出路径。


`SeekPose` 是绘制/命中用的内部呈现状态，不是播放器状态。保持 `UiAction` 的顺序回传给媒体适配层；不要根据轨道厚度、角度、tooltip 或 `focus-visible` 推断是否已经 seek。当前 Mock 仍按本地曲目表上限运行，参考 HTMLAudioElement 的运行时 `durationchange` 与实际播放时钟没有在 Mock 上完成验收。

## 歌词滤镜层（可选后端能力）

`LyricsMotion` 自播放/预览时间选行并运行呈现时钟；外部适配维护排序良好的歌词时间，整曲切换更换 `UiState.player.track` 和配套素材。`sync` 仍在一批 UiAction 应用后调用。内部歌词 pose 和 LINE 诊断不是新的业务事件。

`AssetLoader::has_filtered_layers` 默认为 false；支持时 `filtered_layer(scratch, screen_bounds, sigma)` 当场渲染程序生成的 ImGui 临时 draw list。调用时字体纹理需可用；返回 texture ID 至少活到主 draw list 全部提交。某个 View 需要同时引用多张未销毁的层；勿返回同一个每次覆盖的临时句柄。参考独立 D3D11 宿主：每次 `begin_owned_draw_list` 重用 slot；scratch 内容以预乘 FP16 绘制，Gaussian 过滤后还原直通 alpha，主画面将组合后的歌词层做边缘渐变。该实现拥有 immediate context，仅用于样例，不能在其他宿主已绑定设备状态时直接调用；宿主需实现自己的状态管理、DPI 与离屏合成约定。未支持时可编译，绘制向量与文字仍保留，退化为裁切且没有模糊和渐变，不能用于视觉等价验收。锁定 DPR 1；高 DPI 和其他后端未验。

### 音乐岛内容组

`IslandContentPose` 是独立于尺寸弹簧、侧栏和播放器的呈现状态。展开/收起的挂载进场、展开后的首次换页 effect、后续方向翻页均由 `Controller` 维护。绘制和子控件命中共用 `island_content_geometry.hpp` 的局部投影；音乐外层裁切仍用与 SVG 同源的轮廓。Seek 先反投影判断命中，定位时按原版 `getBoundingClientRect()` 的投影后水平包围盒换算。不要把变换角度或透明度当作业务状态或禁用条件。

独立 D3D11 样例把原生内容组临时画到 RGBA 层，再一次性合成透明度、模糊和透视，无截图资产。宿主不支持 `filtered_layer` 时退化为无模糊的仿射方案，不能据此做视觉等价验收。需要支持层内歌词素材和随后整组使用的不同资源句柄，均须活到主绘制提交。

`replay --inspect` 在两端帧已捕获之后记录只读数据，便于对照原版动画矩阵、ImGui pose 和输入命中；正式 `--verify-reference` 仍不携带诊断探针。

### 敌情与性能的外部快照

`UiState.foes` 所有权在适配层，`Cooldown` 只表示意图，原生视图按下一份快照更新 HP/冷却/死亡态。已经聚焦的冷却标签：Enter 在按下时激活，空格只有释放且焦点仍有效时才激活；宿主需要保留 `Frame.released_keys`，不能用新的按下代替。控件卸载时不再接受旧释放。

`UiState.island_monitor` 驱动岛内性能页；`main_monitor` 是菜单指标，互不覆盖。定期更新快照中的数值及固定 40 样本的 `history`（旧到新、0–100）；独立 Mock 用 500 ms 节拍，实际适配无需模拟原版随机种子。`Controller::sync` 会把 FPS 数字变化和展开挂载映射为短暂 jolt，把 CPU、GPU、内存百分比映射为独立过渡；图形历史直接画当前快照。`PerfPose` 只用于绘制和动画中溢出命中，不是状态输出。Perf 内容没有新的业务按钮：共享岛面动作仍为 `IslandVisibility`/`AppSelect`。适配示例不连接任何真实进程或设备。

### 键盘焦点及生命周期

真实宿主把一次实际按键的 down/up 分别送进 `Frame.keys` / `Frame.released_keys`，以及当帧 Shift/Ctrl/Alt/Super。空格激活依赖同一个已聚焦按钮仍存在并收到释放，失焦或卸载后不应从适配层补点击；Enter 按下即激活。键盘顺序不取自鼠标命中表，焦点不会调整鼠标热区；滚动条指针拖拽与已聚焦滚动条的键盘滚动分开。`keyboard.target`、`keyboard.visible`、`focus.active` 和 `menu.list.scroll_top` 只是 `--inspect` 的只读字段，不是给宿主驱动状态的接口，也不代替原始事件。浏览器外围的 Tab 步数不适用于独立程序。

开场网点使用可选 `AssetLoader::draw_radial_tiles`：输入是原生凸多边形、逻辑像素的周期/内外半径和 RGBA，不需要截图或额外资源。独立 D3D11 主机按 framebuffer DPI 程序绘制；未实现该接口的后端在支持 32-bit 索引或 `RendererHasVtxOffset` 时使用 ImGui 裁片图元，在不支持分段的 16-bit 后端只画爆裂底色，避免顶点超限。这是有记录的兼容降级，不等于视觉验收。标题半透明期间使用已存在的程序图层接口，未实现 `filtered_layer` 的宿主回落到逐笔绘制。

菜单用户透明度与开场淡入使用 `filtered_layer(..., 0)` 隔离整窗，再一次混合到其兄弟背景上。该层可包含已生成的子图层纹理，载入器需保留每个结果直至主绘制提交；不支持时逐笔 alpha 仅作兼容降级。此路径不接管真实宿主背景，也不改变输入命中。

`panel-shadow.png` 是 `prepare_assets.py` 根据 `FRAME_OUT` 和对应 CSS 滤镜生成的局部静态纹理。复用既有 `AssetLoader::image`，不新增宿主 API。原生在面板局部坐标透过整组变换合成该软影；不调用捕获接口，也不在每帧重做滤镜。旧包未带此文件时使用旧的简化阴影；尺寸错误会给出重新生成提示。简化路径不能用于新的视觉验收。

### 灵动岛音乐：外部状态、封面与前景滤镜

- 宿主先应用动作，再发布 `UiState.player`：曲目前进传 `UiState::track_direction=+1`，返回传 `-1`（包括环绕）；`0` 只为无方向数据的适配层按索引差推断。该字段描述**已经提交**的换曲，不是请求；不要手动启动绘制动画。播放器应区分请求、加载、实际开始/暂停、`position` 与失败。当前 Mock 在接受 `PlayToggle` 当帧更新 `playing`，不代表真实 HTML 媒体事件时序，也未实现播放中换曲时的完整 450 ms 排队淡出。
- 封面沿用源图生成的 320px 缩略图，使用纹理宽高、源焦点和裁片在 C++ 合成；不依赖网页或录屏。标题、封面、目录、均衡器用各自的动画时钟。播放音符优先使用 Windows 可用的本地 Segoe UI Symbol，不把系统字体打包；缺少该字体时保留星形，音符不保证在替代后端可见。封面网点渐变栅格属于待对齐项。
- 音乐目录与收起/展开歌词的模糊是**各自前景层**的 Gaussian；`filter` 之后再受外层裁片。不读宿主背缓冲，不需要游戏底图或背景采集。宿主若未实现 `filtered_layer`，文字、剪纸和命中保持，省去 blur、图层透明度隔离等效果，仅为可用性降级；可用独立 D3D11 预览逐帧核验，不能用半透明色块或把降级视为视觉等价。
