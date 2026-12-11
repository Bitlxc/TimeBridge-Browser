# TimeBridge 开发规划

> 项目管理文档
> 创建：2026-11-29
> 维护者：AI Agent 团队

## 项目目标与完成边界

### Git 检查点

开始改动前运行 `git status --short`。重构、跨文件改动或批量替换前，先确认受影响的源码已有可恢复的 Git 检查点；不擅自提交或覆盖用户尚未提交的改动。每完成一个独立且验证通过的工作单元就提交，明确记录所跑的测试和未验证的范围。用 `git diff --cached --check` 和 `git diff --cached --stat` 检查增量提交。构建产物、运行日志、虚拟机镜像和私钥不入库；没有明确授权不配置远程仓库或推送。

TimeBridge 的目标是成为一款在 Windows 98 SE 上可独立使用的 H5 阅读浏览器。开发和当前功能验收以 Windows 98 SE 虚拟机为准；Pentium III 实机性能与硬件兼容性测试后置，不得以虚拟机结果代替。

首轮完成不代表实现 Chromium 级别或完整的现代 Web 标准。按 `ARCHITECTURE-NEXT.md` 逐步扩大通用 HTML/CSS 支持；用开发时未为该站点编写规则的页面验收已声明支持的组合。复杂或不支持的内容应在可行时降级为可读结果。JavaScript/WebSocket 以已实现且有测试覆盖的子集为准，不称为完整 JavaScript 引擎。

达到本轮项目目标（包括 HTML/CSS、限定范围的 JavaScript/WebSocket、视频阶段及其验收）后，也不作为停止开发的信号。网页兼容性采用滚动目标：每个验收批次通过后，立即从未用于实现该批功能的页面中选下一组样本，覆盖不同页面类型或结构，先复现问题，再扩展通用 HTML/CSS/限定 JavaScript 能力并回归 Win98 SE。优先实现可复用的标准能力，不因单个样本擅自加入站点规则；只有已通过陌生页面通用验收后，才单独评估站点专属优化。复杂内容仍可读降级，并明确标注兼容边界。

持续扩展必须以性能为约束而非事后目标：新增能力要有正确性回归，并在相同样本、视口和缓存条件下对照首屏/整页/交互耗时、峰值或静态内存、固定缓冲和资源请求上限；不能测到的指标明确标为未知，不得无限扩大缓存、队列或缓冲区来换取表面兼容。若出现回归或超预算，先优化成本；仍无法满足时保留可读降级并记录边界。Win98 SE 虚拟机负责功能验收，桌面数据只作开发对照，不能代替 PIII 实机性能结论。每轮样本、结果、性能证据和遗留限制写入 `PROGRESS.md`。当一批目标完成时，给出下一批陌生页面/标准缺口及对应回归入口，继续推进而不是把项目标记为永久完成。

视频播放属于正式项目范围，按 [`TimeBridge-Video-Design.md`](TimeBridge-Video-Design.md) 单独分阶段交付，不因浏览器主线优先而删除或降为可选项。B 站是后期验收样本，不等于视频内核格式；未完成授权直连样本验收前，不宣称 B 站可播放。视频播放尚无源码和运行证据时，必须明确标记为未实现。

项目完成的证据门槛：每个功能分别记录源码实现、现代 Windows 构建/自动化结果、Win98 SE 虚拟机运行证据；适用时记录签名 EXE、测试动作、截图和日志。虚拟机可以证明来宾功能行为，不能证明 PIII 帧率、内存余量或实机性能目标。P3 实测在用户机器可用后单独补充。

---

## 项目状态

- 纯图标静态 `<label>` / `<a>` 降级仅限单层 BMP 私用区字形及简单分隔符，且必须有 `title` 或 `aria-label`；`aria-label` 优先。可见文字、嵌套内容、隐藏内容、代码和脚本动态节点不替换；标签回退遵循相邻源码空白，不新增点击范围或请求。改动时跑 `tests/check_article.ps1`、`tests/icon_labels_autodebug.py`（桌面与 `--guest`）、`tests/reader_symbols_autodebug.py`，再用 `tests/guest_public_pages.py <签名 AutoDebug EXE> django-project-origin sphinx-primer-origin` 检查陌生页面和 Back。内置 Unicode 字体别名修改必须重建字体资源并进行 Win98 UTF-8/别名逐像素对拍。

- CSS `visibility:hidden/visible` 已覆盖正文文本、链接命中、图片和 flow 背景 surface：隐藏内容保留行/盒布局；隐藏文本与图片不绘制，隐藏链接不命中；显式 `visible` 后代可恢复文本绘制和对应链接命中；隐藏图片仍按资源策略取回并以尺寸参与布局；隐藏 surface 不画背景，后代背景回退最近可见祖先。列表标记与禁用复选框标记沿用隐藏文本路径。`visibility:collapse`、表格分隔装饰及其它独立绘制层的完整语义尚未验收，不得称为完整 CSS `visibility`。回归使用 `tests/check_article.ps1`、`tests/css_visibility_autodebug.py --guest`、`tests/rfc9110_autodebug.py` 和 `tests/object_fit_autodebug.py`；检查隐藏像素、布局高度、资源请求、续读及 Back。性能对照未采集时明确标为未知。

- 复杂双栏、表格或多栏页面在四个完整图面占用后，可补绘最多四个属于链接的微型图片：链接所有者必须可验证，且至少一个拟合轴有明确值并不超过 32 px。另一轴可由图片固有比例确定；解码前按最多 32×32 在既有图面尾部预留，解码后复核真实尺寸并按实际像素发布。仍受原来源策略、图集时间/请求预算及 16 个附加视图上限约束，不得增加完整图面或独立位图。运行 `tests/packed_navigation_icons_autodebug.py`（桌面与 `--guest`），验证普通锚点、`nav`、表格、自动宽度 SVG 像素、一次取回、点击和 Back；再用 `tests/reading_windows_autodebug.py --go --guest` 验证陌生公网页面。Go 小图图标通过解码日志不能替代该受控像素回归；SVG 页脚图像须检查真实截图像素。

- 普通 GET 搜索的固定参数包含有值的具名提交控件、`type=hidden` 和带 HTML `hidden` 的普通文本输入。保留空值和源码顺序，禁用隐藏字段及模板内字段不参加提交。每表单最多 4 项固定参数，合计 256 B，复用原有搜索动作槽和来源检查。用 `tests/check_article.ps1`、`tests/go_packages_search_autodebug.py --replay` 和 `--guest` 验证预算、两处搜索、准确 GET、Back 和取消。

- 响应式页眉搜索复用原生折叠的布局发布和历史。最多一处，探测仅限带单 ID 和可读标签的声明式 SVG 图标按钮。目标须属于同一 `header`，ID 唯一，由作者 `display:none` 隐藏，且只包含受支持的 GET 搜索表单。保留隐藏祖先与作者可见布局。提交沿用原有 CSP、同源检查和源码保留额度。用 `tests/check_article.ps1`、`tests/search_form_policy_autodebug.py --collapsed` 和 `--guest --public` 验证边界、展开、关闭、提交与 Back。

- 静态搜索支持显式 UTF-8 和有界的惰性模板。一个有效的 `form-action` 必须在其所在 CSP 中允许 `'self'`，多份策略取交集。初始表单动作及后续重定向均限同源，重载保留提交限制。复杂或受限的表单显示原正文。用 `tests/check_article.ps1`、`tests/search_form_policy_autodebug.py` 和 `tests/search_choice_autodebug.py` 验证模板、来源、策略交集、Back 和零跨源请求。

- 静态正文中最多四个独立 GET 搜索入口。前瞻限 8 KiB 与 64 个标签或注释。可见搜索框和提交输入共用动作，具名提交按钮要求显式值，按源码位置编码。发布时限制同源并检查文档策略，在原标记遍历中先分配有效搜索的目标槽，仍共用 64 个槽位。用 `tests/check_article.ps1` 和 `tests/reader_search_autodebug.py` 回归两种字段顺序、80 个前置链接、取消、结果页重查和 Back。用 `--guest --arch` 验证公网手册搜索。

- 专用搜索面板允许一个同源 GET 表单包含一组单选下拉框和一个关键字框，选项限 8 个已声明值的平面选项。参数按表单源码顺序编码。页面策略限制时使用阅读回退，结果页沿用正文排版。用 `tests/check_article.ps1`、`tests/search_home_window.py` 和 `tests/search_choice_autodebug.py` 验证默认选项、分类变更、精确 GET、Back 和政策边界。

- 普通网页的只读输入框发布初始值，空值使用提示文字。第一批覆盖 `text`、`search` 和省略类型的输入。映射复用现有文本替换和行布局，禁止把隐藏字段或密码框发布为正文。其他普通字段保持只读。用 `tests/check_article.ps1` 与 `tests/text_fields_autodebug.py` 回归实体、上限、隐藏状态、周围链接和 Back。

- 普通长文跨段会替换正文控件。若当前焦点在正文控件，跨段时保留主窗口键盘入口。段尾的 Page Down 跨段仅响应一次新按键。用 `tests/reading_windows_autodebug.py --input PAGE_DOWN` 和 `--input WHEEL_DOWN` 覆盖正文控件与主窗口、跨两段、两次 Back 和一次源文档请求。该测试发送窗口消息，真实输入设备需要独立验收。

- 恢复分段历史时，拒绝跨响应版本复用源码偏移和段内滚动位置。分段失效时从新版页首发布并清理当前历史项。用 `tests/reading_windows_autodebug.py --changed` 验证淘汰和重新请求，用 `--origin --guest` 验证陌生长文原站及后退像素。

- 普通长文续读在可见段落或标题前保存源码偏移，保持 28,000 B 发布预算。段底的用户向下滚动进入新段，原布局的程序化定位、续排及选区拖动仍沿用段内坐标。历史项保存段内位置与源版本，近期段落可复用已解析快照，保留源响应时重新解析不发 GET。用 `tests/check_article.ps1` 与 `tests/reading_windows_autodebug.py --guest` 核对边界无丢字或重复、只下载一次、两段 Back 原位及现有锚点和双栏回归。

- 大于 `TB_WEB_CAP` 的 HTML 使用固定 `image_payload` 保存源文，并允许进入长文分段阅读。段内图片只能写入源文末尾的空闲区域，起点必须是 `document.length + 1`，保留 `document.length` 处的 NUL 终止符；请求容量严格受 `TB_IMAGE_CAP - image_payload_offset` 限制，容量耗尽时跳过图片，不得移动或扩容源文。续段复用同一源文且继续校验源版本。用 `tests/large_document_image_reuse_autodebug.py --guest` 验证 >256 KiB HTML、首段图片像素、跨段内容、单次主文档请求和 Back 像素；同时保留 `tests/reading_windows_autodebug.py --guest`。

- 预览外页内链接只登记已有需求键命中的可见普通块 ID，沿用原正文和标记预算。同页跳转复用仍由当前文档持有的 HTML 和样式。源缓冲被其他页面接管后按目标 URL 重新加载。运行 `tests/late_fragment_autodebug.py`、`--reuse` 和 `--eviction`，覆盖编码片段、外部 CSS、非零滚动位置、Back 前后对拍、重复点击和资源请求计数。

- 带 URL 片段的长文可以从预览外的可见普通块 ID 开始发布。继续复用固定正文、盒和标记预算，并保留祖先样式。测试隐藏重复 ID、缺失目标、空范围回退和来源页 Back。运行 `tests/check_article.ps1`、`tests/late_fragment_autodebug.py --direct` 和 `tests/fragment_landing_autodebug.py`。同页点击在完整回归中另验源响应复用与 Back。

- 自然高度且顶部对齐的长双栏可以在完整测量前先发布首屏。两栏分别在硬换行处取样，只暴露双方均已具备确定坐标的视觉前缀。字符就绪查询分别检查两段已发范围，保留源码索引。续排保存两栏自己的硬行、边距和图像游标，按时间与工作量检查点分批追加到同一行表，完成后统一提交视觉索引。对拍续排前后的坐标和绘制。运行 `tests/python_long_sidebar_autodebug.py --measure first-paint`、`tests/lane_first_paint_autodebug.py --pictures --reuse` 及其 `--interaction`，覆盖正常及反向两栏、选区、首屏和后续图片、续排中滚动、锚点、切页和 Back。

- 普通表单在通用阅读路径可发布说明文字，但仍遵循隐藏属性和作者 CSS。单选下拉框最多探测 8 KiB／64 个平面选项，选择最后一个显式选中项或首个可用项，只发布显示标签。多选、列表框、复杂标记和超限保留可读回退。改动时运行 `tests/check_article.ps1` 和 `tests/select_reader_autodebug.py`，并用 `--guest --origin` 检查真实筛选目录的正文和 Back。

- 两行具名双列图文 Grid 可把最多两个普通自动项放入第三行。先保留三个显式项和图片跨行，再用现有稀疏游标跳过编码中的第三列。图片列未达上限且第三行同列有文字时，用现有有界行宽测量补足 `fit-content`，并在既有布局中共享列坐标。窄栏、超行和部分定位走可读回退。运行 `tests/check_article.ps1` 与 `tests/grid_media_autodebug.py --extra`，另保留原平层和 `--nested` 回归。

- 双列图文 Grid 可在两行显式区域后将一个同类嵌套 Grid 放入第三行第一列。尾项走独立源码范围，宽度取外层第一列，复用原视觉行与图片拟合，内层不适合并排时在该列纵排。外层图片列采用已有的 `fit-content` 上限，为尾项保留稳定宽度。尾部相同引用只在尺寸与底色匹配时共享现有图面。修改时运行 `tests/check_article.ps1`、`tests/grid_media_autodebug.py --nested` 及无参数平层回归，并用 `mdn-nested-media-origin` 检查原站页尾 JPEG 像素和 Back。

- 第三行允许一个嵌套图文 Grid 和一个普通直属块，按源码顺序落入左右轨。切分前核验连续源码范围，第三行定位在资源拟合前生效。兄弟块不参与内层轨高计算。若内层宽度不足，则仅按源码顺序在所属轨纵排，另一轨保留同一行起点。三条视觉行流按屏幕横坐标发布，字符和链接索引保持源码顺序。测试见 `tests/check_article.ps1`、`tests/grid_media_autodebug.py --nested-peer` 和 `--mirror-peer`。

- 正文首屏配图和紧凑图集共享 20 秒协作预算，图集另受原 4 秒上限。单次图像接收停滞上限为 5 秒。同源 HTTPS 复用连接在读取超时且未收到响应字节时可新建连接重试一次，仍检查导航取消及批次预算。已收到任何响应字节时沿原替代内容回退。用 `tests/article_image_tls_autodebug.py --stalls` 覆盖零字节重连、截断、持续滴流、像素、请求序列与 Back。

- HTML 图片宽高接受前导空白、整数数字前缀和紧接数字的 `%`。作者 CSS 优先；百分比高度仅在有确定内容高度的直属普通父盒或现有固定 Grid 图片轨道内换算。普通四图用满时，简单静态文档可从最近取得的同引用 64 KiB 内响应追加至多四次小尺寸变体尝试。输出不超过 64×64，装入现有图面的剩余空间，请求数维持原配额。回归覆盖 `tests/check_article.ps1`、普通紧凑图集和 WPT `img-dim.html`，检查像素、单次取回及 Back。

- 双列图文 Grid 支持 `fit-content(Npx) 1fr` 与镜像顺序。只接受两个命名行、一项单图跨两行、另一列两个普通项，页脚可以为空。解码按图列宽度上限拟合，发布时用已解码的实际像素宽度求列宽。`1fr auto` 优先让第一行吸收图片跨行的额外高度。复用现有网格槽、图像配额、视觉索引和 Back 缓存。容器太窄或结构不支持时按原文顺序发布。回归用 `tests/check_article.ps1`、`tests/grid_media_autodebug.py` 及 `mdn-media-objects-origin` 的照片像素断言。

- 确定像素高度的单列重复行 Grid 共用六项和 32 个显式行的占位位图。流内项先占位，绝对定位项只涂色。`auto-fit` 折叠空行，`auto-fill` 保留空行，容器保留原高度。重叠矩形共用已有视觉片段，后退恢复相同边界。跑 `tests/check_article.ps1`、`tests/grid_vertical_repeat_autodebug.py`、`wpt-grid-auto-fit-vertical-repeat-origin` 和 706 行首屏对照。`minmax(Npx, 1fr)` 在折叠后按累计边界分配高度，整数外边距与相邻块折叠。另跑 `wpt-grid-auto-fit-collapsed-rows-origin` 验证固定行与弹性行相邻的页面。带文字的子项、隐式增轨及其它弹性系数沿用可读回退。
- 相对定位的重复列 Grid 支持固定高度空项上的 `position:absolute; inset:0` 实色覆盖层。纯绘制覆盖层和普通空项共用六项容量。覆盖层横向边界在空轨折叠之后按网格线计算，纵向填满网格。它不参与占位和行高，绘制时按文档顺序覆盖普通实色矩形。中间定位包含块、偏移长属性、自定义层叠、含文字覆盖层和显式纵向定位保留可读回退。用 `tests/check_article.ps1`、`tests/grid_positioned_repeat_autodebug.py` 和 `wpt-grid-auto-fit-positioned-repeat-origin` 验证。

- 重复网格的正负列线号在确定显式轨数后解算。`grid-auto-columns` 支持一个固定正像素值。隐式列占用同一组 32 位位图并参与宽度和跨格计算。`auto-fit` 只收起空显式列。纯绘制项可小于 32 px，含文字的栏仍需满足最小宽度。回归用 `tests/check_article.ps1`、`tests/grid_implicit_repeat_autodebug.py`、已有固定与弹性样张及 `wpt-grid-auto-fit-implicit-repeat-origin`。

- 固定高度空项也支持 `repeat(auto-fill|auto-fit, minmax(Npx, 1fr))`。先按网格内容宽和像素下限放置全部项目。`auto-fit` 用所有行的占位并集保留被跨列覆盖的轨道，然后扣除可见列缝并均分剩余空间。共享的整数边界保持列缝和右侧边沿。符合空项条件后复用原绘制事件，已有文字网格继续走原路径。用 `tests/check_article.ps1`、`tests/grid_empty_paint_autodebug.py --elastic`、`tests/grid_auto_repeat_autodebug.py` 和 `wpt-grid-auto-fit-flexible-empty-origin` 回归。

- 使用默认内部表格角色的 `tr`、`thead`、`tbody`、`tfoot` 不建立 padding 盒。保留原表及单元格布局和行字体、颜色。表头和表身共享列停止点。跑 `tests/check_article.ps1`、`tests/table_row_boundaries_autodebug.py` 和 `tests/repository_columns_replay.py ... images` 的列分隔、Back 像素及原图断言。

- 横向自然高 Flex 只在包含块可能提供确定高度时，把百分比高度交给定高能力判定。普通自动高度和仅有 `min-height` 的父盒使用自然换行。单独占满一行的 `width:100%; box-sizing:border-box` 项可保留水平像素内边距，单一固定宽子块的 auto 项把内边距计入外部基准。先用外宽分行，再把内容宽交给子盒，现有最小可读宽度和原文回退仍生效。用 `tests/check_article.ps1`、`tests/flex_padded_wrap_autodebug.py`、定高正反向换行及 GitHub 完整保存页验证。保存页和原站的布局、取图结果分别记录。

- 自然高度的三固定列 Grid 支持有界的单格、跨行、跨列和单轴或全自动稀疏放置。四条 `grid-*-start/end`、`grid-area` 和行／列简写写入独立级联槽，变量简写只更新获胜的边；非法声明不覆盖旧值。每页仍共用八个候选槽，每组至多六个直接项、三行、2,048 源字节，列宽接受 32–511 px 整数。用 9 位掩码先放明确矩形，再放固定行，最后把固定列和全自动按原序放置。每个固定起始行有自己的游标，末阶段的游标保留项目起点；遇到指定列小于上一游标列时换行。跨距内列缝计入文字宽度；单行定自然基高，纵跨扣除行缝后按短跨度优先补高。仅纵跨合并视觉事件，复用三路索引和底色缓存。重叠、无名称的负行号、密排、隐式扩列、超三行、复杂子项和过窄容器可读降级。跑 `tests/check_article.ps1`、`tests/grid_spans_autodebug.py --axis`、`tests/grid_area_autodebug.py --longhands`、公网 Example 6、5、2、4、1 的坐标／Back 像素，以及旧固定单列 Grid 和嵌套双轨回归。

- 三固定列自然高 Grid 和固定单列 Grid 支持有界的 `[name]`。名称区每次导航重置，最多 64 个区分大小写的 ASCII 名、32 张轴映射，每轴 12 个名。只解析直接父 Grid 的命名线，兼容重复名称的正负序号以及裸名称优先匹配 `-start`／`-end`。数字格位与跨距进布局带，滚动和缓存复用原索引。复杂命名模板、命名 `span`、缺失名称和越界保持可读降级。改动时跑 `tests/check_article.ps1`、`tests/grid_spans_autodebug.py --axis --named`、公网 Example 7 的坐标、跨距像素与 Back。

- 固定像素 `repeat(auto-fill|auto-fit, Npx)` 可使用横向跨格。计算基准是直接网格内容宽，最多 32 列、3 行、6 项，每行最多 3 项。用三个栈上占位字依双轴明确、固定行、稀疏自动顺序安排项目。发布前把跨距和间距折成实际像素，视觉索引和原文字符索引仍各管自己的顺序。`auto-fit` 在放置完成后合并三行的占位字，排除整列空轨并保留被跨格覆盖的列。纵跨、隐式扩列、重叠或超限走原文阅读回退。回归用 `tests/check_article.ps1`、`tests/grid_fixed_auto_fit_autodebug.py`、`tests/grid_fixed_auto_fill_autodebug.py`、公网 Example 20 和既有 `minmax()` 样张。固定宽重复网格可发布全为固定正像素高度的空项。绘制事件可以共用同一源码偏移并使用视觉行滚动，保持字符索引为空。检查纯绘制页、相邻正文、不同项高、跨格、滚动、后退、旧固定行和 [WPT 原站](tests/auto-debug/wpt-grid-auto-fit-collapsed-gutters-origin.tbs)。专项入口为 `tests/grid_empty_paint_autodebug.py`。

- 自然高单列 Grid 最多支持六个非空直属块、六行及 2,048 源字节。先预留显式数字行，再让自动项按原文顺序填空位。在相邻内容边界可核对边距及内边距归属时，按视觉行发布，沿用原文文本、链接和字符索引。重叠、跨度大于一格、复杂子盒和不可读窄宽回退。用 `tests/grid_explicit_rows_autodebug.py` 验证多行链接、边距、空行、原文选区和后退，用 `tests/check_article.ps1` 及公网 Example 14 验证行位置。

- 自然高三轨 Grid 支持一个 `auto` 加两个固定像素轨。资源拟合前用直接内容盒宽扣两个列缝及固定轨，核对每轨和每项扣内边距后至少 32 px。作者显式 `width` 或 `max-width` 需要较宽的盒子时，复用既有宽内容区。可见直属项内的 `<br>` 仅在连续原文范围、同一排版带时提交。多 `auto`、过窄轨、网格直属 `<br>`、复杂子盒和超限仍可读回退。用 `tests/grid_responsive_areas_autodebug.py` 对拍三种 `auto` 位置、跨行选区和 Back，再运行 `tests/check_article.ps1` 与公网 Example 13 的 600 px 几何断言。

- `grid-template-areas` 使用独立级联槽，每导航最多 32 张 3×3 区域图，名称共用命名线池。每个区域只保存名称和两组边界，连续点是一个空格位，非矩形或行长不齐的无效声明不覆盖旧值。通过区域生成的行线与显式行线按轴合并，数字格位沿用已有占位与绘制；显式空尾行保留行缝。当前支持三固定列自然高，以及现有固定单列中的单格。超限、复杂轨道及无法无损排版的子项可读降级。回归 `tests/check_article.ps1`、`tests/grid_spans_autodebug.py --axis --named --areas`，并检查 Grid by Example 11 的位置、宽度和 Back 像素。

- 固定单列 Grid 支持最多三条像素行轨；直属项可以为空块或有一条原文硬行的文字块，同组允许混排。空块仅占视觉区间，不占字符或热区。简单显式单格先占位，余下项目依源序进入空轨；与定高 Flex 共用整数 `align-content` 分配。文字逐项按源序测量，再依视觉轨道发布，链接与选区保留原文偏移；换行后实测高于项目时整组按源顺序显示，不覆盖后续正文。复杂装饰、跨格与超限保持可读回退。每页仍最多八个候选，不加视觉行预算或图面。修改时跑 `tests/check_article.ps1`、`tests/grid_fixed_rows_autodebug.py` 普通、`--text`、`--mixed`（桌面与 Win98），及公网旧空块的精确坐标和 Back 像素断言。

- 同一定高 Flex 分组路径也支持 `align-content: center/start/end/flex-start/flex-end` 和这些值的 `safe` 形式。正余量按整数分配；在水平书写模式中 `start/end` 始终是物理上／下，`flex-start/flex-end` 随 `wrap-reverse` 换边。负余量保留原行距和完整正文，不实现显式 `unsafe` 或溢出裁切。不增加视觉索引、图面或资源配额。改动时跑 `tests/check_article.ps1`、`tests/flex_space_between_autodebug.py --positional`、WPT center（50 px 三组、两端各 25 px）与 Back 像素对照。

- 定高横向换行的 `align-content` 支持 `space-between`、`space-around`、`space-evenly`。先扣实际占高及作者 `row-gap`，按累计比例分配正余量，空间不足不压缩正文。两种换行方向共用路径；只有一组时 `space-between` 贴跨轴起点，另两种居中。位移与背景起止参与缓存，不增加字符、热区或图面。跑 `tests/check_article.ps1`、`tests/flex_space_between_autodebug.py`（含 `--distributed`），以及 WPT 的 between/around 像素断言，不能仅验 Back。Grid 跨轴分配和复杂高度仍未实现。

- `flex-flow` 将方向和换行分别送入现有层叠槽，与长属性、变量和 `!important` 共用优先级。定高横向换行只提交无复杂装饰的独立轴：直属项有可确定的高度和基准，默认对齐要求各行最高项加行距等于容器声明高度。`wrap-reverse` 对最多 2,048 字节的轴按源序测量、按反序发布行组，同一组内仍按原来的横向顺序，较短项贴跨轴起点（物理下边）。整轴未测完不发布；留白不增加字符或点击热区，布局缓存必须保留底色终点。涉及此路径跑 `tests/check_article.ps1`、`tests/flex_fixed_wrap_autodebug.py`（含 `--reverse`）和 `tests/flex_wrap_wpt_pixels.py`，检查 `wpt-flex-flow-wrap-origin` 与 `wpt-flex-flow-reverse-origin` 方块的数字位置。不能以正文可见和 Back 成功作为几何通过。

- 单列 `auto 1fr auto` Grid 与单增长项的纵向 Flex 共用整页页脚贴底。只接受从根到 `body` 和普通包装层连续的 `height:100%`，及页面级 `min-height:100%` 和三个可确认的直接在流块。对自然高度不足的页，用实际 EDIT 排版区计算尾块前的额外视觉间距，复用中段背景终点，不增加正文行或命中区。只在确实贴底时清除多余的末端 EDIT 光标行；自然溢出的长页保留原滚动。Flex 只接受中间项整数增长、自然基准（含不定容器中的 `0%`）、未受限高约束，拒绝多增长项、自动纵边距与重排。验收 `tests/grid_viewport_tail_autodebug.py`（含 `--flex`）、`tests/check_article.ps1`，及 `mdn-sticky-footer-origin`、`mdn-flex-sticky-footer-origin` 的来宾画面；`READER_HEIGHT` 仅供 AutoDebug，不代表发行版可调窗口尺寸。

- `object-fit:cover` 对已确定宽高的 JPG、PNG/Adam7、GIF 首帧在解码阶段按图片位置裁切，之后复用旧的定点缩放/混合，不加整图面；资源复用键必须比较宽、高、限制、拟合模式、位置和底色。单列 Grid 的 `max-content Npx 1fr` 可为第二个在流直系 `img` 的 `height:100%` 给出高度；只接受可验证的 3–4 个普通直接项目，匿名文本、显式放置或超限取消该高度。独立卡片的标题高度不共享，不能把图片强行同顶。验证 `tests/check_article.ps1`、`tests/check_image.ps1`、`tests/grid_image_track_autodebug.py`（含 `--codecs` 与来宾）及 MDN `mdn-card-rows-origin` 的真实图像 200 px 和 Back。

- `object-fit:contain` 在两轴确定时按原图比例计算内图，复用既有缩放器并在同一缩略图内从末行向前移入框中。输出尺寸参与原图片布局，空白填图面底色。保持 JPG、PNG/Adam7、GIF、SVG 的现有缓冲和预算，沿用拟合模式参与图面复用的判定。同源同尺寸且拟合模式不同的图只共享压缩字节。验证 `tests/object_fit_autodebug.py` 和 `tests/check_image.ps1`。

- `object-fit: none`、`scale-down` 对确定宽高的图片在本机计算自然尺寸和内容盒的交集。`scale-down` 在编解码器选择缩放级别前按原尺寸判断是否缩小；JPEG 自然裁切按原像素取，缩小分支保留缩放 IDCT。PNG/GIF 复用裁切和行缓冲，SVG 只光栅化可见范围。仅有 `viewBox` 的 SVG 将其用作比例并按默认对象尺寸拟合。保留同一缩略图填底和既有容量。改动时跑 `tests/check_image.ps1`、`tests/object_position_autodebug.py --natural`（PNG、GIF、SVG）以及原站 `--guest --origin-none`、`--origin-scale-down` 和 `--origin-none-svg ratio`。

- 默认及显式 `object-fit: fill` 在尺寸确定后应用 `object-position`，包含自动高度。两轴剩余空间为零，按最终整数平移比较图面复用键。光栅图保留原缩放采样网格并在同一缩略图内平移和填底，SVG 直接画交集。完全移出盒时仍验证原图。改动时验证 `tests/check_image.ps1`、`tests/object_position_autodebug.py --fill png|svg|gif` 和 `--guest --origin-fill`，覆盖等效位置复用、单次取图、像素与 Back。

- `object-position` 将方向关键字、归一化后 ±819.1% 内的百分比和 ±8,191 以内的整数 `px` 编入原位置字段。长度和百分比均可从边缘计量。常规 0–100% 保留原缩放和舍入，超出 0–100% 的位置按最近整数像素求交。`cover` 在光栅图缩放前求盒内可见范围并按整数源像素裁切。`contain` 在原缩略面先向前压紧裁区，再倒序移入最终盒，空白填用图面底色。位置参加已解码图面复用比较，同 URL 的不同位置可共用压缩响应。小数 `px` 和可折叠为百分比加像素偏移的 `calc()` 适用于确定宽高的 `cover`／`contain`／`none`／`scale-down`，包括 `var()` 和右／下边缘归一化。百分比保留 0.1% 精度，偏移保留 1/16 px。每导航最多 64 组不同的非零小数偏移组合，文章标记保存实际值供解码和图面复用。百分比乘以图片盒与拟合对象尺寸的差，合上偏移后才取整。字号单位、非线性表达式、超编码范围，以及 `cover`／`contain`／`none`／`scale-down` 的自动轴仍沿用可读回退。改动时增加 `--calc`、`--calc-svg` 和 `--guest --origin-svg-range`，检查同 URL 不同偏移、导航重置和 Back。静态 SVG 的 `cover` 复用目标盒求交，在最终图面中按拟合视口映射并只栅格化可见部分，避免放大后的中间位图。改动时用 `--svg-cover` 和 `--guest --origin-svg` 验证外溢裁切、底色与原站短图像素。密集图集在下一次请求覆盖传输缓冲之前，用原最后一份小响应生成最多四个变体，并把像素追加至现有图面尾部；沿用 16 次额外尝试及共享等待上限。回归入口为 `tests/object_position_autodebug.py`、`--dense`、`--lengths`、`--guest --origin`、`--guest --origin-contain` 和 `--guest --origin-percent-range`。另复跑多格式解码、Grid 拟合及滚动补图。

- 上述单列卡片处于已提交的外层 Grid 同行时，默认伸展路径按最高项目分配余量。仅将短卡第四个直属块所在带延后、延伸卡片根背景；不插入空白正文，不延伸任意子盒，不重排标题或图片。记录根表面的视觉终点供布局缓存复用。`start`、`center`、显式项放置、卡片垂直外边距、混合内轴、单项末行或分栏未提交时不做此伸展。验证 `tests/grid_card_stretch_autodebug.py` 的同色同字号尾块、双／三轨和倒序、空白命中、选区、Back；原站 `mdn-card-rows-origin` 用 `--mdn-compare` 对拍页脚和相邻区。此机制独立于整页 Sticky Footer。

- 自适应 Grid 支持 `repeat(auto-fill|auto-fit,minmax(Npx,1fr))` 的 1–3 条轨。按直接容器内容宽加列隙算可容纳的轨数；`auto-fill` 保留空轨，`auto-fit` 只消掉整列未使用的轨和相邻间隙。整数余像素分给末端轨，既有行流接管后续排版，不增布局、网络、缓存或图面配额。`grid-gap`、`grid-row-gap`、`grid-column-gap` 与现代名称复用同一层叠槽。超限、显式放置、一般 `minmax()`、内轴三轨等仍回退。跑 `tests/check_article.ps1`、`tests/grid_auto_repeat_autodebug.py`（桌面与来宾）以及 `guest_public_pages.py` 的 `mdn-card-layout-origin`，比较真实同排坐标和 Back 像素。

- GridRows 复用双轨的宽度求值、既有行发布和视觉槽，先确定图片拟合宽度，再按较高一侧推进下一行。2–8 个直属项按原文顺序填轨；两项可因 `order` 交换物理位置，选区保留原文偏移。居中/交换/多行不叠加到内轴；超限、过窄或显式放置仍可读降级。运行 `tests/grid_rows_autodebug.py` 检查跨栏拖选、链接与 Back；原站用 `guest_public_pages.py` 的 `wai-apg-widget-grid-origin` 对拍并排坐标、原图像素与 Back，不能用解码日志代替可见截图。

- 宽表二级路径只在普通整行表放不下时启用。使用直接容器宽度；每列先取最长不可断部分，再按自然宽度缺口分配剩余，不能为适配样本改文字或扩大行/像素区。仅等列、普通静态 HTML、3–12 列、每组最多 64 行、每页最多 4 组，每源行至多 512 字节和 64 个片段。片段沿源码顺序存放，共用可视槽中的范围；坐标、AA 绘制、命中、选区及 Back 共享。每个可视切片正常只传一次既有 DIB 条；缺字仍可 GDI 降级。跨格、复杂盒或空间不足保留可读文字。回归 `tests/table_wide_wrap_autodebug.py`、IANA 注册表、WAI 跨行表、Python 长表和普通长页。

- 正文获准的同源 HTTPS 图片可在本次图片批次内复用一个空闲连接；PackedGallery 和普通四图共用。与 CSS 共享槽但按角色隔离，批次结束或取消必须关闭。明文、独立看图、匿名跨源及重定向腿不使用图片复用。只保留已消费完整且边界明确的响应；`304` 验证失败先关闭再重试。不得延长图片时间或增加额度。回归 `tests/article_image_tls_autodebug.py` 的像素、304、分块、关闭、断尾、批次、新导航和 Back，并保留跨源图片/CSS、原站、普通首屏的检查。

- 本机 InlinePictures 仅在简单单流带中合排连续且已解码的小图（拟合不超过 64×64），普通空白折叠为一格，按直接内容带宽度换行、不同高度底对齐。保留 CRLF/source 偏移和独立链接，真实 `<br>`、缺图 alt、文字、块和样式带不得粘连；第一处明确小图后的 `<br>` 可以复用预留换行，但不得吞掉第二处。画面、链接和选区共用每片 X；图像邻接、空白、尺寸按当前布局参与缓存键，缓存不能持有像素或链接指针。回归 `tests/inline_pictures_autodebug.py`（另跑 `--cache`）、`tests/packed_gallery_autodebug.py --dense` 和普通首屏。此子集不涵盖图文混排和复杂布局内的多图。

- 视口补图只接收首轮未试过、仍有独立 alt 行的静态小图。保留原四次首轮请求和 PackedGallery 路径；后续请求只在阅读位置已滚动且候选真实进入视口时串行发起，最多四次逻辑取回、每响应 32 KiB、输出最多 160×160，单次 10 秒/每页 20 秒工作软预算。在已有缩略图暂存中完成解码，按实际像素数追加到原四个图面的空闲尾部。禁止覆盖已发布图和紧凑存储。切页取消。受支持的短静态页（≤16 KiB 阅读正文、≤256 本机行，不处理表格/浮图/多栏流/折叠交互）才以既有 Flow 重排成功图，并按原正文字符锚点恢复位置。选区、鼠标捕获或菜单期间不发布。读图成功后离页才改写一次现有 Back 快照；禁止存储的响应撤销旧快照。回归 `tests/late_picture_autodebug.py`（普通、`--packed`、取消、CSP、no-store、选区），以及 `tests/guest_public_pages.py` 的 `wai-apg-late-pictures-origin`、PackedGallery 和长页首屏。不要把该切片描述成任意长度页面、淘汰常驻图或完整 lazy-loading。

- 普通四图面占满、图像候选拥挤且 HTML 未截断时，另尝试最多 2 张显式 `max-width` 有界、拟合轴不超过 96 px 的响应式缩略图；不要求页面达到 PackedGallery 的 8 个小图阈值。共用原图请求/CSP 策略、32 KiB 小图响应与文章图片总时限，专用额外处理最多 2 秒。先按 `fit.limit × 96` 在四个既有图面中预留连续余量，解码后再核实实际尺寸和已用像素；没有余量则跳过，不覆盖已发布像素，不增大图面、视图或传输缓冲。修改时跑 `tests/check_article.ps1`、`tests/responsive_picture_tail_autodebug.py`（桌面与 `--guest`）、`tests/packed_gallery_autodebug.py` 和 `tests/packed_gallery_limits.py`；`tests/guest_public_pages.py <签名 AutoDebug EXE> django-project-origin` 额外跳到两张补绘图并对原始 PNG/SVG 颜色做 Win98 截图像素断言，再检查锚点/Back。PostHog 三个原图主色至少 12 px，募捐 SVG 的三个原色各至少 8 px；单有资源解码日志不算显示通过。该样本仍须单独检查 logo 与文字的浮动布局，不能因像素出现就宣称 CSS 排版对齐。
- PackedGallery 仅为拥挤、简单、静态单流补绘明确尺寸的小图，不为页面增加整图像素面。先保留原四图，再用现有缩略面解码，按实际像素占用填原四面的余量；软预算约 4 秒，最多加 16 次逻辑取回、每响应 32 KiB、共 20 处发布引用。视图只读，Back 只保存池编号、尺寸和实际像素，按原顺序重建；借用独立缩略面须使其缓存失效。维持原 TLS/CSP、浮图和表格配额。已合格的连续小图可并排，不以 PNG Suite 三图像素对拍作为全站通过。修改时跑 `tests/packed_gallery_autodebug.py`、`tests/packed_gallery_limits.py` 的容量、缓存、慢响应，并回归普通长页首屏与图片策略。
- 四个常驻图面限制唯一的完整解码面，不限制文档中对同一只读面的重复引用。额度耗尽前仍须验证来源、拟合尺寸和 matte；只有源、拟合结果及 matte 均相同，才可绑定已有视图。不能把同源但不同尺寸或底色的图误当作可复用项。用 `tests/repeated_image_autodebug.py` 检查四张唯一图及重复显示、单次请求、零图面超限和 Back 像素；并回归 `tests/packed_gallery_autodebug.py` 与 `tests/packed_gallery_limits.py`。

- PNG Adam7 交错解码仅借用尚未发布的 `TbThumb` 像素区暂存完整 RGBA8；源像素最多 608×240（总数上限，不是每轴上限）。输出像素数不超过源时逐行先转换到已有 ARGB 行，写入前缀不得越过已消费源范围；扩张时要求输出与源同槽不重叠。沿用原透明度、SWAR 半尺寸和面积滤波，不新增表面或静态像素区，不改变普通 PNG 逐行路径。分次扫描与滤波均可取消，只有完整解码及块校验成功才发布；超限仍 alt 回退。回归 `tests/check_image.ps1`、`tests/png_adam7_reference.py`、`tests/png_adam7_autodebug.py`，包括 1 像素边、不同位深/tRNS、原尺寸/缩放和 Back。Adam7 阶段的 PNG Suite 直连曾确认四个槽被其它候选占满；`-AutoDebug -ImageTraceSummary -Variant Adam7Trace2` 专用构建汇总预算跳过，不启用到普通版或默认 AutoDebug。紧凑像素存储与可见引用的边界见上方 PackedGallery。

- 普通单流文档中连续未显示、无外层链接、无替代文字、无独立背景表面的图片行在发布时合并为一行 `[Image unavailable]`，源偏移仍用于分带、间距、锚点和选择映射；不跨新段、样式带、锚点或实际显示图。表格、Flex/Grid、多栏及浮图的保留行暂不合并。空 alt 的链接图在解析阶段生成可点击 `[Open image link]`，成功绘图时与原 alt 相同隐藏。用 `tests/empty_pictures_autodebug.py`、图片优先级、图文表格和首屏回归验证，不扩大四图表面/请求预算。EmptyPictures 阶段仅改善原站文字；后续小图像素证据单列，不把提示文字当图像支持。

- 简单两列表格中的图文混合行可以用原四个稀疏双流发布槽（与正文浮图共用）。每表最多 64 行、混合行最多 1,536 源字节和一张定宽图；同表统一列停止点，在解码前测量固定图宽和单元格硬行。保留原 `空格/制表符/空格` 三个发布单位但不画多余分隔空行，单元格分别排版，按最高者推进下一行。轨道号高位标识混合表，不扩大逐行记录。失败图片保留同格 alt；跨度、复杂分带、超预算或窄表回退。混合行的完整网格和表格内 `float` 尚未支持。修改时运行 `tests/picture_cells_autodebug.py`、`tests/figure_intrinsic_autodebug.py <EXE> --picture-cells` 及普通/长表、跨行、首屏回归。PNG Suite 的图片组空白留作新样本，不能以只通过标题和 Back 当作视觉验收。

- 简单 HTML 表格支持有界 `rowspan` 与 `colspan` 混排。逐行记录不扩容；页面只追加 64 个稀疏跨度记录，工作线程用 12 列存活槽，`rowspan=0` 延续到当前行组末尾。空占位用无字符的行首停止点，实际单元格间制表位、网格边、绘制与命中共用坐标；续行不能复制链接或文本。碰撞、分带、过宽/长行或其它复杂结构局部回退。在 EDIT 可放入超过 255 个原生字符单位时，普通正文按完整字形切视觉行，不放大绘制缓冲。跑 `tests/table_rowspan_autodebug.py` 和 `tests/guest_public_pages.py <AutoDebug EXE> wai-irregular-tables-origin`，另回归列跨度、长表和普通首屏。

- 规则长 HTML 表可在逐行记录耗尽后使用一个共享末列方案：2–4 列、同字号与容器、无跨度、每页至多一组，最多 512 行／24 KiB 且沿用现有制表位额度。不扩大 256 条逐行表格数组；测前置列，末列按容器折行，Back 保存共同停止点。保持可见图片和复杂表的局部回退。跑 `tests/table_row_boundaries_autodebug.py` 两种模式（`--shared` 与默认），并复跑 Python 原站首尾列坐标及 Back；逐行表底色和行跨度未由该路径支持。

- 本机 CSS 多栏列表复用既有视觉行流，不改原文偏移。用实际内容宽计算 2–3 栏和 `normal` 栏缝；只给已验证每项一个硬行、字宽确实能放下的平坦列表提交。宽度驱动的候选可选全宽，但必须有实际多栏收益，并保留已有栏和表格。每页 8 组、每组最多检查 12 KiB 正文、最多 5 个附加带；扫描确定切点，不存逐项偏移。字宽预检按硬行切成最多 4 KiB 的输入段，复用既有转换缓冲，不扩大 Flex 总测量上限。改动时跑 `tests/multicol_reference_window.py`、`tests/multicol_lists_autodebug.py`（`--advanced`／`--long-list`）及来宾 SQLite；保持复杂碎片化和超预算单栏降级。

- 普通 HTML 的页内 URL 别名按 HTTP(S) 协议、主机和有效端口、字面点段规范路径、精确查询串确认；重复斜杠、尾斜杠、百分号拼写和查询有无不被抹平。只比较片段之前的 URL，片段仍用现有可见 `id` / `<a name>` 坐标。预扫描最多 128 个候选，别名最多占 32 个需求键中的 8 个；`<base>` 禁用别名优化。复用已发布布局和历史；找不到已发布目标的非字面别名走原导航，不吃掉可点链接。不改地址栏片段，不增加资源授权。变更时跑 `tests/same_document_autodebug.py`（含 `--guest` / `--aliases-only`）、`tests/fragment_landing_autodebug.py`、`tests/css_import_autodebug.py`、外链 CSS 和首屏续排回归。

- 静态 HTML 的初次跨文档 `#fragment` 只跟踪一个到达目标，不占链接槽。候选按原字面拼写、百分号解码试取，各自先匹配 `id` 再匹配 `<a name>`，同类用首项。只定位有输出行的可读目标，原片段最多 256 字节；HTTP 仍不发送片段，重定向无片段时继承。合并发布边界时换成 EDIT 实际坐标；先用同一布局工作在定时切片中得到目标及其一屏，再显示，剩余行后台续排。已保存的历史位置（含第 0 行）优先于首次来访；同页链接、常规首屏、取消仍复用原路径。用 `tests/check_article.ps1`、`tests/fragment_landing_autodebug.py --guest`、`tests/first_screen_autodebug.py` 及内核、Sphinx、SQLite 原站回归。

- `<nav>` 与字面 `role="navigation"` 子树共享每页 64 个链接标记／16 KiB 的解码 `href` 小计，不扩大全页标记与字符串区。仅调整链接优先级，不把 ARIA 地标转换成原生 `nav`，不引入布局、菜单或 CSS 语义。发布顺序为页内锚点、正文 URL、侧栏 URL，仍共用 64 个目标槽和 64 KiB 目标区。原地续排后复用槽时，网络目标显式覆盖旧页内坐标。用 `tests/check_article.ps1`、`tests/content_link_autodebug.py --details`（来宾加 `--guest`）及 `tests/guest_public_pages.py` 的 Linux 内核文档/Sphinx 原站测试。跨文档 `#fragment` 用独立首屏回归验收。

- 单 AVC 轨 fMP4 复用现有解码队列与帧调度，用单调时钟锚定首帧，暂停及网络断粮期间冻结。保留单轨与 AAC-LC 双轨的独立验收。含音轨且无设备时读取初始化段后回到正文，提示在状态栏显示。回归入口为 `tests/check_aac_decode.ps1 -LocalAv`、`tests/media_sync_guest.py <签名播放器探针> --player`、`tests/video_no_audio_autodebug.py` 和 `tests/network_video_window.py`。探针客户区截图复用实际绘制函数，证据范围是来宾客户区输出。网络纯视频用 `tests/network_video_autodebug.py` 覆盖 HTTP 和带独立测试 CA 的 HTTPS，检查缓冲保留的红色帧、续播后的蓝色尾帧、缓冲时关闭及 Back。

- 视频同步采用三件独立证据：固定样本的解码 PCM/闪光 PTS、实际提交帧相对 `waveOut` 设备播放位置、最终窗口/音频输出。短提示样张是精确对拍用例，不可代替整段或 P3 的偏差分布。先跑 `tools/generate_media_sync_fixture.py --verify-reference`、`tests/check_aac_decode.ps1 -LocalAv [-Device]`，再跑 `tests/media_sync_guest.py <签名探针> [--device]`；来宾设备模式没声卡必须失败，不准偷切无声模型。提示样本及采样统计只在测试件，不增加正式 Reader 的工作量或大小。

- 无站点规则的静态 `<details>/<summary>` 在 Win98 本机实现。每页最多 32 个源码顺序槽，含隐藏和嵌套项，切换不得改变后续槽 ID；折叠内容不进入正文、链接或图片请求队列。输入源快照最多两份，各 256 KiB 有效负载（另计固定元数据），不落盘；历史恢复不得留下缺少输入源的空按钮。可见标签缺失、页面/样式禁止保留或超预算时保留可读正文。阅读区 Tab/Shift+Tab 在披露控件间移动，Enter/Space 激活，拖选不误触。资源切换沿用现有 CSP 和四图上限。使用 `tests/check_article.ps1`、`tests/native_details_autodebug.py` 和 `tests/guest_public_pages.py` 的 `wpt-details-closed-origin`、`htmlreference-details-origin` 回归；不要把原站初始状态检查当作执行了 WPT 驱动。已支持的 `[open]` 属性选择器随原生开关重算，原始字面值只保留至首次关闭；重开用空属性值，不得误还原 `open=false`。原站样本加 `govuk-details-style-origin`，检查 5 px 作者边距与 Back。同名静态折叠区跨父级互斥，按 HTML 实体解码、区分大小写、最多 63 个 UTF-8 字节，按源码首个打开项优先。`:open` 只匹配原生 `<details>` 的有效展开状态，不能把任意元素的 `[open]` 当成 `:open`；闭合和同组切换继续共享重排和历史路径。用 `--groups` 与 `--open-pseudo` 分别回归属性和伪类。没有 DOM `toggle` 事件、对话框或选择框的 `:open`、动态插入分组。

- 本机普通内联脚本最多 8 段，合计 16 KiB，复用脚本暂存缓冲和 2 MiB VM 分配上限。保存每段源码结束位置和可见文字槽水位，执行时只公开已出现的槽，不能拼接脚本改变声明提升和严格模式。初始化全部成功才发布文字，失败回退整批写入和回调。涉及此路径时跑 `tests/js_scripts_autodebug.py`，同时回归旧单脚本、定时器及只读 WS/WSS。
- 本机 JS 定时器共 8 个固定槽，`setTimeout`/`setInterval` 和两种 `clear*` 共用 ID；单次回调执行前释放槽，重复回调结束后重排，不追补错过的周期。WS 通知仅在队列变化时重新安排已有 `TB_WEB_TIMER`，导航时销毁页面 VM；不要为每个定时器建 Win32 计时器或线程。回归 `tests/js_timers_autodebug.py`、`tests/wss_autodebug.py` 和 `tests/local_js_window.py`。这里只支持显式有界的函数回调与文本槽，不增加 DOM、脚本下载或网络权限。

- 中文 Win98 的内置 `TimeBridge Reader` 用 `reader_symbols.c` 和构建期 `emoji_codes.inc` 将少量 CP936 不可表示的字符／序列映射到字体 BMP 别名。原文和 URL 保留 UTF-8，发布、表格与 Flex 测量共用解码规则；ASCII 发布走直接拷贝。修改须保留已发别名、固定字体增量和空白换行含义，并以 `tests/check_article.ps1` 和 `tests/reader_symbols_autodebug.py` 验证。此路径不是通用字素塑形，私人别名不承诺原 Unicode 剪贴板语义。

- GIF87a/89a 只显示第一个图像块：严格 MIME、256 KiB 输入、4 Mi 像素画布、64 KiB 交错索引和 4,096 字典项。透明索引按真实显示背景合成；PNG/JPEG/SVG/GIF 复用旧串行工作区。不增加请求槽，不能用首帧验收冒充动画播放。运行 `tests/check_image.ps1`、`tests/gif_reference.py`、`tests/gif_autodebug.py`（Win98 用 `--guest`），直连 `unicode-gif-first-origin`、`w3c-legacy-layout-origin` 验证像素及 Back。

- 图片超过现有四处容量时，先排正文内容，再尝试 `<nav>` 内的链接图和显式不超过 32 px 的表格窄格图；宽高已明确超出该图标尺寸的格内大图不因窄格提示降级。提示只用于取图次序，不参与选区、链接或表格几何，也不影响四图以内的原顺序。窄格只从当前 `td/th` 的 CSS 或 `width` 取得，不能继承到无宽度的新单元格或从不确定百分比猜测。仍使用固定四取回／四显示额度，跳过的可选可点 `alt` 保留。回归用 `tests/check_article.ps1`、`tests/image_priority_window.py`（Win98 用 `--guest`）及 `tests/guest_public_pages.py <调试 EXE> gimp-crop-origin wai-informative-origin`。

- 简单 `em/rem` 尺寸在作者层叠后、发布 16 位盒和拟合图片前求值；`em` 用经过行内祖先继承的计算字号，`rem` 用根字号，不能用已舍入且受阅读字体上下限约束的绘制字号。复用标记的 16.16 值，不增加每元素缓存。涉及 `var()`、尺寸零值和根字号时跑 `tests/check_article.ps1` 与 `tests/font_relative_dim_autodebug.py`；公网 Logo 用实际像素边界排除误读横幅。
- 8 位 Huffman 渐进式 JPEG 在串行图片工作线程里使用已有 IJG。按采样补齐后的系数 ≤512 KiB 仍只走内存；Win32 对 512 KiB 以上、1 MiB 以内的系数才使用有界临时文件。所有分量共用同一文件的独立区间；内存窗口仍在原预算内，累计读写 ≤24 MiB，2.5 秒协作截止，最多 24 扫描。文件不可用、取消或超限均保留替代文字；不要增大网络/表面配额或让普通单扫描路径退到磁盘。跑 `tests/check_image.ps1`、`tests/local_image_window.py`、`tests/guest_public_pages.py <调试 EXE> w3c-eiffel-origin wai-dog-origin wai-informative-origin`；`w3c-figures-float-origin` 另外验证排版，不能用单图通过替代。

- 通用浮动菜单仅接受带 `list-style:none` 和包含浮动的 `overflow` 的独立列表：最多八个可见直属单行项，物理 `float:left`，可有一个最后的 `float:right`。按本机已有字形和内边距坐标计算占位；同高可换行，不能安全并排时保留源顺序。视觉槽复用现有索引存储，不增加每行槽位或改 Flex/Grid 的三行流。新组必须完整提交；用 `tests/float_menu_autodebug.py` 验证窄宽、换行、点击、空白和拖选及后退。不是完整 float 流、图文环绕或下拉菜单脚本支持。

- 图文环绕独立于浮动菜单：最多四个有明确宽度或简单自动宽度的原生左／右浮动 `figure` 或块级 `div` 候选，各需正好一张已解码图。按真实父盒、横向内外边距和 96 px 最小正文宽度选择；只把相交的普通行放进同一个双流视觉索引，原文、图片链接和字符选区顺序不动。清除本侧或两侧、遇另一浮动、复杂盒或到容器边界时不再缩窄；小栏、坏图、过长图注、嵌套布局或不能安全测量时保留可读源顺序。没有完整的通用 `float` 语义。自动宽度仅用单张已拟合图片和有界普通图注原生度量，排除 alt；不重新解码，不改普通块几何。对依赖父盒的图片尺寸（`max-width:100%` 除外）、复杂子盒或不能测量的图注回退。表格内浮图须独立解决单元格尺寸与行高。改动时跑 `tests/figure_intrinsic_autodebug.py`、`tests/figure_wrap_autodebug.py`、`tests/float_menu_autodebug.py`、Flex/Grid/表格回归和 `tests/guest_public_pages.py <调试 EXE> w3c-figures-float-origin`；复测 Win98 首屏和 ETA。
- 相邻同父浮动兄弟目前未实现通用并行块布局。`tests/float_siblings_baseline_autodebug.py` 是刻意断言已知错误位置的失败基线，不得计为通过验收；要实现时扩展固定容量布局记录和已有双 lane 行发布，先覆盖同向/异向、窄宽回退、链接、选区、后退，再将基线替换为正向几何断言并用 Win98 原站复验。不得用站点选择器或增加逐页/逐行缓冲掩盖缺口。

- `img` 的替代文字与图片共用一条源码保留行：成功解码才在发布时跳过 `alt` 字节，未请求、被拦、超预算或失败时保留文本；不要在解析时删除或往正文注入像素占位字符。成功图像的外层链接以实际画出的矩形命中，失败标签以正文选区/链接坐标命中；拖拽仍是选区。合并相同发布坐标的边距事件，历史保留原始 `alt` 和已解码图像，按同一发布规则重建。用 `tests/image_fallback_autodebug.py` 回归本机排版和原生 EDIT 回退，再跑图片排序/几何、SVG 策略和页内锚点；公网回放不代替原站。

- 外链 SVG 路径支持 `A/a`：弧标志逐字节读取，支持串写、半径修正和退化语义；每段至多四段三次曲线，沿用设备像素细分、边数、取消与工作量上限。弧的临时量不进入通用路径栈帧，不建立中间位图。只额外允许跳过单个有界 `data-name`，不能用它注册片段或放宽其它属性。回归 `tests/fixtures/elliptic-svg.svg`、`tests/svg_arc_autodebug.py` 和 `tests/guest_public_pages.py` 的 `wai-apg-arc-origin` / `wai-apg-people-origin`；独立看图通过不能算 APG 首页图卡显示通过。

- 外链 SVG 的路径、直线、圆和椭圆在相似变换下支持有界实色虚线。图形局部编译最多 8 个数值；奇数列表逻辑复用两遍，每条子路径重置相位。已扁平化的弧长片段直接写入既有边表，按非零绕数扫描，半透明连接不重复混色。混合零值、百分比/带单位的列表、非相似变换和超预算不发布。不要为虚线扩大边表或图片工作区。用 `tests/svg_dash_autodebug.py`、`tests/svg_reference.py` 和 `tests/guest_public_pages.py` 的 `wai-apg-widget-origin`、`wai-apg-box-origin`、`wai-apg-widget-card-origin` 测实际图片和后退。

- 受支持的静态 SVG 图形和分组可用 `display="none"` 隐藏。隐藏子树仍通过有界 XML 验证，之后跳到兄弟节点以省去路径编译和绘制。可见图形的 `display` 限 `inline`/`block`，可见节点的通用 `opacity` 仍超出子集。回归 `tests/check_image.ps1` 及 `tests/guest_public_pages.py` 的 `mdn-media-objects-origin`，验证原始 24 px 图标和 Back 像素。

- 同一 `g` 内连续的自闭合圆点仅含 `cx`、`cy`、`r` 时，可以共用一条源码跨度记录。各圆独立消耗工作预算，沿用父组变换、裁剪和绘制顺序。直接位于 `svg` 或 `g` 下的单形状 `clipPath` 与 `defs` 共用本地引用处理。线性渐变把 `stop-opacity` 写入现有颜色查找表的高字节，绘制时合并填充透明度与边缘覆盖率。用 `tests/check_image.ps1` 验证 576 个裁剪圆点、重叠半透明顺序和渐变像素，用 `tests/guest_public_pages.py` 的 `wai-apg-circles-origin` 验证 Win98 原图及 Back。

- 外链 SVG 文字限单层静态 ASCII 标签与五种预定义 XML 字符引用，每标签最多 64 字符。使用预烘焙 Atkinson Hyperlegible 轮廓并复用原边表，支持基线、字号、字距、锚点和变换。复杂文字仍走图片可读回退。32 位 GCC 将 SVG 函数统一按 64 B 对齐，修改编译布局时用 `tests/check_image.ps1` 先做同图、同输出尺寸的解码交替对照。Win98 复跑 `wai-apg-label-3-origin`、`wai-apg-label-4-origin` 与 `wai-apg-widget-grid-origin`。

- Inkscape/Sodipodi 元数据只按 `src/svg_image.c` 的元素白名单忽略：根 `inkscape:version`、`sodipodi:docname`，根下自闭合 `sodipodi:namedview` 的画布/编辑状态，以及 `g` 上的 `inkscape:groupmode`、`inkscape:label`。新增字段必须证明不影响绘制，并保留未知键、重复键、未声明命名空间、事件属性和未知元素拒绝。W3C 标志回归用 `tests/test_image.c`、`tests/svg_editor_metadata_autodebug.py` 和同尺寸 Edge 对照；不得降低通用 SVG 像素阈值来掩盖差异。

- 页内片段需求复用作者 CSS 预扫描，最多 32 个片段键／48 个补充锚点；同拼写下可见 `id` 优先于 `<a name>`，原拼写优先于一次 URL 解码。隐藏或惰性的目标不发布，空锚点应对齐下一正文行，不跨过紧邻图片占位。改动时跑 `tests/check_article.ps1`、`tests/navigation_panels_window.py`、`tests/fragment_targets_autodebug.py --guest --public`，保留实点和后退像素检查。

- 主文档一次有界续收只允许定长 identity HTML/纯文本/Markdown、强 ETag 及至少 256 KiB 可信前缀；同 URL 追加请求必须是匹配的 206、精确范围、总量和版本。禁止拼接完整 200、变更、截断或策略不一致的响应。复用正文缓冲，整页未齐时不发布、不缓存；源站与回放证据分别记。更改时跑 `tests/document_resume_autodebug.py --all-guest` 及 `tests/large_page_trace_guest.py --paced-resume`。

- 本机行布局保留预格式化正文的原始制表符。普通行用选定字体的 8 倍平均字符宽作默认停止间距，在视觉行内从起点计算，并与表格显式停止点、绘制、选区、命中和 Back 共用原字符坐标。窄栏当前行放不下制表位时按可用宽度处理，保证继续排后续文本。沿用固定行和表格停止点额度。块级作者 `tab-size` 支持继承、`initial`、`unset`、`var()`、0–64 无单位值和 0–256 px 长度，允许最多两位小数。无单位值按当前字号下测得的空格宽度换算，布局带用整数像素停止点。制表宽度参与布局缓存比较。变更时跑 `tests/css_tab_size_autodebug.py`、`tests/check_article.ps1` 和 `tests/code_tabs_autodebug.py`，覆盖普通与共享长表、首屏续排、`--public go` 与 `--public freebsd`。Go 原站需对照实际缩进坐标。
- 外链 SVG 的内嵌样式表支持单个类选择器及其逗号列表，仅匹配自身的完整类名。呈现属性先应用，同权重类规则按样式表顺序覆盖，行内声明最后应用。固定额度为每图 4 KiB 样式、32 个选择器和 96 条编译后的声明。原始跨度只在串行图像解码区使用，跨导航和跨图解码时重置。根行内 `enable-background` 沿用旧提示校验。改动跑 `tests/check_image.ps1`、`tests/svg_class_style_autodebug.py` 和 `tests/svg_autodebug.py`，检查像素、请求次数、Back 与旧图缓存。公网连接与保存响应分别留证。
- 定长主文档下载超时应显示线上的已收与总字节，不与对端截断混淆；样式停滞仍走原处理，不提交不完整正文。AutoDebug 的 `SO_RCVBUF` 读数不是 TCP 通告窗口。运行 `tests/large_page_trace_guest.py --paced --socket-trace`（见脚本参数）对照来宾按速完成与截止；不以此放宽缓冲或预算。

- 普通主文档可协商 gzip，仅解 HTML、plain text、Markdown；从 4 KiB 窗解到已有正文／图片共用区，压缩体和解压输出各最多 2 MiB，校验完整后才发布。不为图片、`.tbp` 或转换器改变内容编码请求；未解完整正文不得触发 CSS／图片。用 `tests/document_gzip_autodebug.py`（含 Win98）验证边界与后续恢复；`tests/large_page_trace_guest.py` 分开记录原站进度和原字节回放。

- 通用 HTML 的正文 `<style>` 与其前后的作者样式按文档顺序编译，首屏前就生效。复用存在性与变量引用预扫描，不建 DOM 或新增样式区；普通无表在线页不多跑一遍。保留 `type`／`media` 过滤、惰性模板及晚到 `base`／策略类 meta 的回退，保持外链来源政策不变。用 `tests/check_article.ps1`、`tests/body_style_autodebug.py`（含 Win98）检查双栏坐标、源顺序、隐藏资源和后退像素；公网样本单独辨别下载失败与排版失败。

- 外链 gzip CSS 从现有 4 KiB 网络缓冲直接解压进导航 CSS 区，不占用可能仍保存 HTML 的图片区。压缩体与单表解压上限各 768 KiB，整页解压总上限 2 MiB；HTTP 边界、gzip 尾部与校验均成功才缓存/层叠/复用连接。改动时跑 `tests/css_gzip_autodebug.py`（含 Win98 来宾）、`tests/resource_cache_window.py` 和 `tests/cross_origin_css_window.py`。原站 Bitlxc README 和侧栏须分别看像素/坐标；`guest_public_pages.py --replay-bitlxc` 是已保存的答复，不算原站验收。

- 静态 HTML 的显式禁用复选框可用 `[x]` / `[ ]` 保留任务状态，不创建表单字段、热区、控件或资源。隐藏输入和可编辑的表单不走该路径。改动时用 `tests/check_article.ps1` 验证任务状态、邻接链接和 CSS 隐藏；用 `tests/guest_public_pages.py` 的 Issue/PR 模式查原站正文及后退坐标和像素，不把正文通过视作原站样式通过。

- 带分号 HTML 实体由 `demo/bake_entities.py` 生成只读表，正文、属性和原地降级共用；未知、无分号或不符合边界的引用保留原文。改动时跑 `tests/check_article.ps1`、本机动态页及 Win98 GNU 样本；不能仅查原始引用消失，还要检查预期字符出现在已发布正文。

- 正文图片超过四个候选时可按尺寸和 URL 路径提示调整请求先后；同一 `src` 已成功解码后，其它尺寸或重复位置让位于尚未选中的来源，有剩余名额再补。同尺寸可共享解码面；正文标记仍按原文发布。不将后缀当作 MIME 或授权依据，不提高四次尝试、四处可见或解码缓冲预算。改动时跑 `tests/image_priority_window.py` 桌面及 `--guest`，检查请求次序、独立图、重复图和后退，再测原有图文、来源策略及资源缓存。

- 图片的受控单跳 HTTPS 回归用 `tests/image_redirect_autodebug.py`，只信临时测试 CA，不关闭校验；必须同时看来宾像素、目标请求与后退。DNS 返回 `0.0.0.0` 时跳过此项，若无可用地址，明确报告解析结果且不尝试 TCP；不要绕过系统 DNS。公网 CSS 缺失、DNS、图像解码及实际绘制分开记录。

- 两套浅色主题的作者媒体条件都报告 `prefers-color-scheme: light`，桌面鼠标按 `hover: hover` / `pointer: fine`，含任意指针的 `any-*` 对应条件。不读取宿主 DPI 或模拟触屏。HTML 链接、内联 `<style>` 和作者 `@media` 共用判断；不匹配的外链不占请求或字节预算。用 `tests/check_article.ps1`、`tests/desktop_media_autodebug.py` 验证请求、双栏、填色和 Back；不从 `data-*` 推断媒体。

- 套接字上次非阻塞读有进展时，下一次可先检查取消及原时限再试一次；不可读马上转原 `select`，不得轮询或改预算。`tests/receive_ready_guest.py` 用相同的两个 `-AutoDebug` 构建（对照带 `-ReadSelectFirst`）比较请求、复用、像素及系统调用，不用调用数代替耗时。`response_started` 不是字节数；CSS 取回日志末尾 `wait=单表/累计/本次预算 ms` 只进已有诊断事件，不增加事件槽。

- 外链 CSS 的共享等待预算与单次连接、读空闲截止分开。部分响应不得进入层叠、资源缓存或复用连接；后面还有可处理的外链且共享余量至少 3 秒时，给后续输入预留 `min(2 秒, 剩余时间/3)`；最终一份或余量较低时不预留。区分单份时间片耗尽、总预算耗尽和响应截断，不重试重复引用或扩充总资源预算。改动时跑 `tests/stylesheet_idle_window.py`、`tests/cross_origin_css_window.py` 和 `tests/resource_cache_window.py`，区分样张、原站直连和 PIII 性能证据。

- 静态正文触及 28,000 B 上限后不再开启样式带；以源偏移删除无内容末带，发布端追加的预览通知不属于作者带。避免因为假末带把整个前缀及已解码的作者背景图片转入原生回退。用 `tests/check_article.ps1` 和 `tests/image_fallback_autodebug.py`（Win98 使用 `--guest`）核对 UTF-8 边界、图像/背景像素、预览通知、链接及 Back。

- 改首屏发布、后台续排或切页取消时，跑 `tests/first_screen_window.py` 和 `tests/first_screen_autodebug.py`。Win98 来宾用行号、正文坐标、实际点击、源站请求和进度像素验收；不得通过放慢产品定时器或单靠固定延时来证明首屏和续排独立。

- Flex 侧栏百分比和普通块复用同一个整数宽度换算；基准是直接容器内容宽度，不是视口或扣除 gap 后的宽度。用嵌套奇数宽容器和不足 32 px 的栏回归。

- 单行两项 Flex 的 auto 伸缩栏可有固定横向内边距，限唯一增长项、显式 `min-width:0`、另一项定宽不增长。先算外宽再给子盒内容宽。流外子项不参与计数，文字与链接保留，遇可见插项破坏相邻行带时纵排；`flex` 简写 `var()` 展开后三项保留各自层叠。用 `tests/flex_insets_autodebug.py`、`tests/check_article.ps1` 及 Rustdoc 原站复验。

- 单行静态文字 Flex 的定宽项可在任一侧，另一个直接子项占剩余宽度。满足双栏条件且只有两个有效直属项时，支持用作者 `order` 交换物理栏位，选区和链接仍按源码偏移记录。涉及栏宽或顺序时，用 `tests/flex_order_autodebug.py` 与 `tests/flex_nested_lanes_window.py` 覆盖两种方向、链接命中、后退和宽度不足时的纵向回退。给反序候选增加空块识别时，另测保留含内容、锚点或布局样式的直属项。

- `justify-content:space-between` 的两项单行文本复用本机字形测宽和既有左右行流；空间不足、有硬换行或无法安全测量时回退。单项换行 Flex 包装先只提交自身盒宽和位置，再允许其内两项分栏，不占第三条视觉流。用 `tests/flex_space_between_autodebug.py --extended` 检查固定宽度、自然宽度、父盒居中、窄宽、空白命中、跨栏选区和 Back；原站用 `daisyui-pricing-card-origin` 检查标题与价格实际同排。

- Flex 的 `auto` 项可从单个可见直属定宽块取得基准宽度。嵌套 Flex 包装层按单子项精确贴合栏宽提交，多个子项、匿名文字或不确定尺寸走原文顺序回退。双栏和换行路径共用宽度解析，回归见 `tests/flex_nested_lanes_window.py`。

- 自然高度的纵向 Flex 用源码偏移记录直属项之间的整数像素行间距。预排版时按各栏独立累计，间距也参与布局缓存比较。用 `tests/flex_nested_lanes_window.py` 检查嵌套行间距、侧栏高度、空白命中与后退。

- 逐层比较全宽 Flex 包装与普通块的几何。通栏条件包括原文顺序、自然高度和横向几何一致。用 `flex-full-row.html` 测通栏标题、深层盒、内组分栏、排序回退、窄容器与后退。

- 本机双栏排版区分原文行与视觉行。修改绘制、命中、键盘滚动或选区时，使用 `tests/flex_reader_window.py` 和 `tests/block_widths_window.py` 验证原文索引、栏缝与不等高栏；桌面缩放不替代 Win98 来宾验收。
- 双栏几何必须在资源拟合前提交，栏内块、表格和图片共享已调整的父盒宽；不能先按全页宽解码图片再移动像素。回归见 `tests/flex_nested_lanes_window.py`，包含右侧定宽、空间不足纵排与后退。
- 已提交的外层双栏可有一组单行双项 Flex／双轨 Grid 内轴，按所属栏内容宽解算。视觉索引最多三条可见行流，外栏和内栏按各自最高行推进。超出支持边界时只在局部纵排，不能取消原本有效的外栏。改动时跑 `tests/flex_nested_lanes_window.py`。
- 长文预览可在受支持的首个横向 Flex 项达到正文额度时继续发布同父的导航地标。目录占用同一文本预算，CSS 隐藏、模板内容与同级选择器须与常规解析一致。目录不得把省略区冒充为已发布的锚点。用 `tests/check_article.ps1` 和 `tests/python_long_sidebar_autodebug.py` 核对预算、两种点击及不同滚动位置的 Back 像素。
- HTML 的 512 条文字样式记录用满后，遇到需要新范围的链接才压缩尾部 128 条。前 384 条保持完整，受压后的链接保留准确位置，连续同链接才合并，装饰可简化。不得用整行热区替代链接范围。改动时跑 `tests/check_article.ps1` 和 `tests/python_sidebar_autodebug.py`，检查目录页、页内跳转和 Back 的正文像素。
- 双轨 Grid 与 Flex 共用已发布的行坐标。轨道可用既有尺寸表达式和变量：字号相关项在发布前折叠，百分比以直接容器内容宽度求值，每轨仍为 16 位。显式放置及超出支持范围的模板保持原文顺序。涉及轨道、间距或回退时跑 `tests/grid_reader_window.py`、`tests/grid_gap_math_autodebug.py --tracks` 和 `tests/check_article.ps1`。
- 普通行内链接的外侧内边距由本机行布局计算；文字位置、背景、选区和命中不得各自推算。不要往正文插占位空格；链接和表格列几何须纳入布局缓存键。涉及这条路径时跑 `tests/inline_link_boxes_window.py`、`tests/flex_links_window.py` 与 `tests/reader_table_window.py`。
- 简单表格按实际容器和每行字号测像素列宽，行内共用列停止点。单元格包装的块边界只在同格后续内容出现时提交。跨列只合并所跨的边界。多行、跨度冲突、嵌套或超预算时在发布副本使用 `|`，HTML 行尾空列分隔用等长空格替代。表格在工作线程预排版。固定 1,792 个分隔符共享槽供 HTML/Markdown 使用；9–12 轨只有自然宽超过完整内容区才试 14 px、最多再试 12 px，并保留本已更小的字号与无分隔符通栏行。失败只降级该表，不占据后续表的分隔符配额。已有双栏放不下表格时，可在图片解码前尝试完整内容区。接受新宽度前须保留已有并排关系和已能排下的表格。修改表格时验证 `tests/table_adaptive_width_window.py`、`tests/table_wrapped_cells_window.py`、`tests/table_spans_window.py`、`tests/table_peers_window.py` 和 HTML/Markdown 共用路径。 宽表另跑 `tests/wide_tables_window.py`、`tests/wide_tables_autodebug.py` 及 Unicode Emoji Counts 原站来宾验收。 解析有独立几何的表格时，块级 `<tr>` 的布局带从硬行起点开始，不能让空首格发出的分隔符抢在几何前；记录耗尽后也要保住后续内容的正常行发布。用 `tests/table_row_boundaries_autodebug.py` 回归短表空首格、超行数表格、后续表和正文。

- 作者块背景仅绘制有正文或图片行的静态不透明色盒。每篇最多 64 个，按祖先顺序绘制；横向使用排版后的内容盒与左右内边距，纵向跟随已提交的可见行，不把外边距染成子盒背景。图片透明区的解码底色参与同尺寸复用键；如果布局回退到原生 EDIT，不显示与主题底色不匹配的预合成图片，保留替代文字。修改时运行 `tests/check_article.ps1`、`tests/block_surface_autodebug.py` 和 `tests/guest_public_pages.py` 的 `curl-logo-origin`；同时检查固定预算、相邻栏缝和 Back 像素。不要把本切片当作完整 CSS 背景或堆叠模型。
- `:where(:root)` 和单组 `:where()` 属性条件均为零权重。类／ID 的有界 ASCII 转义只在编译时解码，存在性过滤、索引与匹配共用解码后的区分大小写键；未知或超限分支仍让普通逗号组整体回退。修改时跑 `tests/check_article.ps1`、`tests/css_theme_selectors_autodebug.py`、`tests/selector_flow_window.py` 和 `tests/external_css_window.py`。
- 不透明 `oklch()` 复用原有颜色级联与像素格式。常量在声明编译时换算，变量只在既有计算样式路径展开；不在滚动或绘制时换算。只读表由 `demo/bake_oklch.py` 生成，不增加逐元素状态、缓冲或资源配额。色域外做线性通道裁剪；不将颜色函数支持等同于主题选择器或渐变、透明色支持。改动跑 `tests/check_article.ps1` 和 `tests/css_oklch_autodebug.py`，用原站截图另验主题级联。
- `padding` 简写和四个物理长属性在本机复用定点长度；含 `var()` 的简写共用一个表达式入口，按赢得层叠的边取值，不在滚动或绘制时展开。左右作用于已有内容盒。非空、自然高度在流块的整数上下内边距在本机消耗既有稀疏边界槽（192）和最多 128 个稀疏着色节点；节点只扩展自己的底面或最近的着色祖先。相邻普通外边距仍折叠，内边距隔开的子外边距不得跨盒折叠；两条视觉栏各自累计，空白不产生文本行和点击区域，布局缓存比较投影后的几何。百分比、空块、复杂表格／多列仍有降级。普通双项 Flex、已支持的换行 Flex、多行双轨 Grid 与既有可嵌套双项轴的外层留白，用 CSS 轴 ID 与首尾排版带关联；首组之前放共同留白和前项列式 gap，底部留白从最后一组最高栏之后开始。横向解算不成立，则按源序合成普通上下边，不把共同留白分给某个项。缓存比较轴边界和位置键，着色从缓存的轴垂直范围重建。改动跑 `tests/axis_padding_autodebug.py`（含 `--multi`、`--cache`、`--stream`），对拍留白空点、跨组、最高栏、首屏和 Back。旧的 `em/ex` 标记不得吞掉含百分比的计算槽。回归 `tests/check_article.ps1`、`tests/block_padding_autodebug.py`（含 `--cache` 与 `--image`）、`tests/card_padding_autodebug.py` 和 `tests/block_surface_autodebug.py`，同时对比真实原站与 Back 像素。

- 被动正文图片的 CSP 裸 `*` 只在同协议、同主机、同端口生效，包含没有 `img-src` 时的 `default-src` 回退；不授权跨源目标或跨源重定向，不启用 `data:`，不改变 CSS 规则。单策略用首条有效指令，多策略取交集，仍扫描 `sandbox` 与明文升级限制。修改时跑 `tests/image_policy_window.py`、`tests/image_policy_autodebug.py`、`tests/image_redirect_autodebug.py`，分别核对请求、替代文字、实际像素及不同端口的隔离。

当前交付、验证和遗留项以根目录 [PROGRESS.md](PROGRESS.md) 为准。`HANDOVER.md` 保留固定页眉阶段的架构和实机排障记录。

按 [ARCHITECTURE-NEXT.md](ARCHITECTURE-NEXT.md) 扩大通用 CSS 兼容范围。第二级排版在 Win98 本机完成。先以关闭站点适配的构建验收陌生 GitHub 类页面，再开发独立的 GitHub 界面优化。媒体按 [TimeBridge-Video-Design.md](TimeBridge-Video-Design.md) 验收。

- 媒体已建立强 ETag 后，读 Range 遭遇连接关闭或 I/O 错误可重连一次。重试仍用相同 Range、`If-Match`、原 8 秒时限和既有缓冲。只有通过完整性和响应校验才向解复用交付，首次请求失败、证书错误、取消和响应校验失败继续沿用各自路径。验证 `tests/media_http_transport.py` 与 `tests/network_video_autodebug.py --reconnect`，在来宾核对缓冲帧、续播尾帧、退出和阅读位置。
- 单次 `206` 在既有 32 KiB 读窗内完整取回对象才可缺 ETag。该文件的剩余读取只能命中内存，不能拼接第二个响应。fMP4 开放式零偏移单项编辑保持原时间轴，AVC 只忽略片头与 `avcC` 完全一致的 SPS/PPS。涉及这三条路径时跑 `tests/media_http_transport.py`、`tests/check_fmp4_demux.ps1`、`tests/check_avc_decode.ps1` 和 `tests/network_video_autodebug.py --public`，记录直接请求、帧、Back 和内存预算。
- 网络视频开发版采用单槽分片交接：生产者独占 I/O 与解复用暂存，消费者独占现有双轨队列和设备时钟。满队列只能重试提交，不能重读或发布半片。当前共用网络模块仍要求独占租用，必须等生产者退出再归还；不要在第二条线程直接共享取消、证书初始化或 PRNG。涉及媒体改动跑 `tests/check_fmp4_demux.ps1`、`tests/media_http_transport.py --av` 和 `tests/network_video_window.py`。来宾模拟音频与真实声画分开记录。

- 作者 CSS 编译前，先用 8 KiB 文档存在性过滤器记录标签、ID 和类名。不建 DOM；只移除确定缺少必要键的选择器分支，哈希冲突交给原匹配器。裸 `:host` 在普通文档树中是确定不匹配的合法分支，仅忽略该分支并保留同组 `:root` 等规则；不实现 Shadow DOM，不把未知伪类或 `:host()` 当作合法分支。用 `tests/check_article.ps1`、`tests/card_padding_autodebug.py --theme` 和 `tests/cross_origin_css_window.py` 检查容量、层叠与下一次导航。
- 类名和 ID 由名称区保存长度和偏移。规则组回退时回收名称和属性记录。`:where()` 的单组属性条件沿用普通属性桶，权重为零。
- 平级作者 `@layer` 使用每页 32 个固定槽。首次出现决定层顺序，普通与 `!important` 使用相反顺序，自定义属性也必须经过同一优先级。未知层不得当作无层声明。改动时跑 `tests/check_article.ps1` 与 `tests/external_css_window.py`。
- 作者 `var()` 在本机导航阶段解析。支持的尺寸字段和行列间距允许 `calc()`、`min()`、`max()`、`clamp()` 中有类型的定点加减及数值乘除；间距仍不接受百分比。像素和视口单位提前折叠，`em/rem` 用未舍入的字号，只依赖字号的式子不按元素生成节点；百分比用实际父内容宽度求值。保持 2,048 个 12 字节节点上限。父级传递已解析值，子级只在局部变量赢得层叠时建立作用域。变量依赖检查包含回退分支，导航时重置名称、声明和表达式区。回归入口为 `tests/check_article.ps1`、`tests/grid_gap_math_autodebug.py` 和 `tests/flex_nested_lanes_window.py`。
- 本机属性选择器按当前开始标签的有界属性跨度和名称兴趣桶匹配。选择器最多四个复合段；每页最多 512 条规则、1,536 个共享步骤、1,024 个前缀位。组拒绝时恢复预算，只传播本页用到的前缀字；祖先位集和同父兄弟位集分开，`+` 在下一个元素后过期，`~` 不得跨父级或泄漏到下一页。修改选择器时跑 `tests/check_article.ps1`、`tests/selector_flow_window.py` 和 `tests/external_css_window.py`。
- 闭合导航降级只接受 `nav` 内显式关闭的 `type=button` 与紧邻、同父、ID 匹配的面板；匹配的作者 `display` 优先。不要用单独的 `aria-expanded` 隐藏正文。保留普通块的前向页内锚点、隐藏资源不发请求与后退位置回归，见 `tests/navigation_panels_window.py`。
- 通用静态 HTML 可隐含 `html/head/body`，保持样式加载顺序及模板内资源惰性。阅读默认字号定义在 `design/reader/common.css`，构建期生成 `win32/reading_styles.inc`。修改时跑 `tests/check_article.ps1` 与 `tests/document_structure_window.py`，像素框按测得行坐标确定，不假定所有字号高度相同。
- 已解析的 HTTP(S) 文档、资源及重定向引用共用字面点段清理。先校验协议与主机，只改路径，不改查询、片段、重复斜杠或百分号编码。来源与缓存规则保持原样，不将此路径当作地址栏输入改写。改动时跑 `tests/relative_paths_autodebug.py`、`tests/fragment_landing_autodebug.py` 和 `tests/css_import_autodebug.py`。
- CSS 和图片磁盘资源复用需要源站验证。测试覆盖 `304`、变更、损坏和禁止缓存响应，运行 `tests/resource_cache_window.py`。磁盘布局快照有单独的版本、依赖和验证要求。
- 作者纵向像素边距使用有界的源码位置记录，换算有效字符偏移后进入行布局与缓存键。相邻普通块取较大正边距，并排栏分别累计。在文章测试及 `tests/external_css_window.py` 验证段落分隔、坐标、空白命中、缓存失效和后退。
- CSS 宽度条件以视口像素为基准，HTML `media` 与 `@media` 共用比较。`em` 与 `rem` 以 16 px 初始字号计算，`calc()` 加减法使用有界的十进制整数。用 `tests/check_article.ps1` 验证严格边界和畸形表达式，用 `tests/external_css_window.py` 验证资源请求、分栏与后退。原站直连证据另记。
- 主题自定义属性先在固定暂存区按名登记，只编译受支持属性和行内 `var()` 的引用链。必须跨样式来源保留候选定义、原有层叠与作用域；不得靠增长每元素变量表绕过主题压力。用 `tests/check_article.ps1` 和 `tests/external_css_window.py` 验证晚到的尺寸变量、旧导航清理及超限回退。
- 本机普通块用 128 项直接映射表复用相同父盒和横向几何，命中后验证完整键。独立定位的分栏、浮动、菜单、特殊 Grid 行和定宽 `body/main` 使用专用盒编号。解析新文档或重建阅读窗口时清表。改动时用 `tests/check_article.ps1` 覆盖交替块与真实超限，复跑 `tests/block_widths_window.py`、图文双栏、表格和 `tests/code_tabs_autodebug.py --public go`。
- `object-src` 与 `base-uri` 属于 CSS 来源判断中已识别的无关指令。无有效样式来源指令且仅有已识别无关指令时，仅允许同源 CSS。跨源仍要求显式来源及 CORS，多个策略继续取交集。变更时跑 `tests/external_css_window.py`、`tests/cross_origin_css_window.py` 和 `tests/same_origin_css_autodebug.py --guest --passive-policy` 的 TLS 路径。Go Packages 原站回归需分别核对样式响应与本机排版坐标。
- 外链 CSS 可在同一导航中复用原有一个连接槽，键为协议、主机、端口。只留边界明确且已读完的 HTTP/1.1 `200`，或已通过缓存验证的 `304`；发现残留输入、关闭、截断或验证失败就丢弃连接。匿名跨源仍逐响应核验 CORS；主文档与图片不借用此槽。改动时跑 `tests/same_origin_css_autodebug.py`（含来宾 TLS）、`tests/cross_origin_css_window.py`、`tests/css_gzip_autodebug.py` 和 `tests/resource_cache_window.py`。
- 外链 CSS 每个响应最多 768 KiB、每导航成功接收原始字节总量最多 2 MiB。最多 24 个不同请求，URL 共用 32 KiB 存储区，CSS 网络等待共享约 8 秒预算。工作线程直接写入固定区并就地清理。重复引用按文档位置重新参加层叠，不再发 GET。8 KiB 存在性过滤器先跳过确定无关的规则，编译规则仍最多 512 条。资源缓存保存并验证原始响应，用 `tests/external_css_window.py` 和 `tests/resource_cache_window.py` 验证上限及缓存恢复。
- 普通块的 `font-size` 在本机按父级 `em`、百分比或根 `rem` 计算。字号继承保留 16.16 精度，发布布局带时才舍入并限制为 8–36 px。媒体条件仍统一按 16 px 初始字号判断。改动时跑 `tests/check_article.ps1` 与 `tests/document_structure_window.py`。
- 仅含 `frame-ancestors`、`script-src` 和已满足的 `upgrade-insecure-requests` 的 CSP 不应误拦同源 CSS。没有有效样式指令时，未知指令仍保守阻止 CSS，跨源样式不因此获得授权；`sandbox`、HTTP 禁止升级回退和多个策略交集不能弱化。用 `tests/external_css_window.py`、`tests/cross_origin_css_window.py`、`tests/desktop_media_autodebug.py --neutral-csp` 以及 Win98 `w3c-mediaqueries-origin` 验证请求与正文画面。
- 外链 CSS 接受同源及跨源 HTTPS，禁重定向。CSP 按有效指令及多个策略交集判断目标来源。普通跨源 `<link>` 只供本机排版，省略 `Origin`。显式匿名模式发送 `Origin` 并验证 CORS。同一个跨源 URL 按请求模式分别去重，只在当前导航复用字节，不携带凭据、不落盘。两种模式共用已有网络和编译额度。同源资源沿用磁盘缓存规则。涉及来源改动时跑 `tests/external_css_window.py` 和 `tests/cross_origin_css_window.py`。
- 同源外链 CSS 的文件开头可用普通 `@import`，相对 URL 从父表解算，来源和 CSP 仍从文档核验。导入和普通外链共用请求、字节、等候和规范 URL 去重；每页最多 32 次导入展开尝试、4 层导入，活动链比较已驻留 URL，重复有效引用仍按原位置编译。仅在文档、父表、目标表同源时导入。跨源父表不跟进导入且不占展开额度，不支持内联导入、`layer()`、`supports()` 或 CSS URL 转义。打开原生 `<details>` 时导入重放只能读同一批的快照，不能再联网。改动时跑 `tests/css_import_autodebug.py`（含 `--guest`）、`tests/cross_origin_css_window.py` 及 `w3c-mediaqueries-origin`。

- 已完成 16.16 定点流式排版、SWAR 混合、8 带环形缓存、检查点重建、Atkinson Hyperlegible 20 px 正文字形。旧固定页眉版已通过 Windows 98 SE 真机测试。
- Phase 1 几何外壳已接入。两套主题通过桌面自检，淡雅灰蓝版通过 Windows 98 SE 中文 VMware 验证。
- Phase 2 已接入地址栏、最多 5 个标签、每标签历史和阅读位置。两套主题通过桌面自检，用户已确认 Win98 SE 离线交互验收通过。书签和实时资源条待实施。在线导航已接入。已接入本地预渲染页面 `about:folio`。
- 原生双主题启动屏已接入。MMX 是开发基线，包含 x86 汇编像素搬运和 MMX 字形混合。两套主题通过桌面逐像素回归，待 Win98 SE 和 Pentium III 复测。

---

- 网络视频开发版在本机排版发布 `<video controls>` 的正文点击动作。显式 `src` 优先；缺失时检查开头最多 8 个直接 `<source>`，按类型、`media` 和 `media-src` / `default-src` 选择第一个授权地址。候选复用文章标记和 URL 存储区，每个播放器只发布一个动作。排版阶段零媒体请求，播放目标随 Back 快照保留。改动时跑 `tests/network_video_autodebug.py --html`、`--html-sources`、`--html-baseline` 和 `--reconnect`。

## UI 设计方案

### 核心设计语言：点线面几何抽象

遵循包豪斯"形式追随功能"理念，将界面解构为三个基本元素：

- **点（Point）**：状态指示、强调、交互反馈
- **线（Line）**：分隔、边界、导航轨迹
- **面（Surface）**：内容承载、功能区域

**渲染优势：**
- 纯直线、矩形、正圆，无反走样复杂曲线
- 离散状态切换，无动画插值
- 预烘焙圆点掩码 + SWAR 混合
- UI 骨架数据 < 50KB（vs 完整位图 3MB）

---

## 主题配色方案

### 主题 1：淡雅灰蓝（默认）

**设计哲学：** 莫兰迪色系 + 侘寂美学

**核心配色：**
```c
/* 淡雅灰蓝配色 */
#define COLOR_POINT          0xFF7A8B99u   /* 灰蓝点 #7A8B99 */
#define COLOR_POINT_ACTIVE   0xFF5D7A8Cu   /* 深灰蓝 #5D7A8C */
#define COLOR_LINE           0xFFDDE1E6u   /* 淡灰线 #DDE1E6 */
#define COLOR_LINE_ACTIVE    0xFF4A5568u   /* 深灰线 #4A5568 */
#define COLOR_SURFACE_BG     0xFFFAFBFCu   /* 微灰白面 #FAFBFC */
#define COLOR_SURFACE_FG     0xFFF4F6F8u   /* 浅灰面 #F4F6F8 */
#define COLOR_SURFACE_HOVER  0xFFEEF1F4u   /* 悬停面 #EEF1F4 */
#define COLOR_TEXT           0xFF3A4149u   /* 深灰文字 #3A4149 */
#define COLOR_TEXT_DIM       0xFF646E7Bu   /* 次要文字 #646E7B */
#define COLOR_ACCENT_GREEN   0xFF90A8A4u   /* 灰绿 #90A8A4 */
#define COLOR_ACCENT_AMBER   0xFFB8A992u   /* 灰琥珀 #B8A992 */
#define COLOR_ACCENT_ROSE    0xFFB39B9Bu   /* 灰玫瑰 #B39B9B */
```

**特点：**
- 低饱和度，降低视觉疲劳
- 像阴天的天空，宁静不刺眼
- 克制的配色传达专业、可靠
- 经典、永恒，不会过时

**适用场景：**
- 通用浏览、技术文档阅读
- 专业工具、企业级应用
- 技术用户、极客向产品
- 长时间使用的场景

**文化参照：**
- 莫兰迪静物画的灰调美学
- 日本侘寂哲学（不完美之美）
- 北欧设计的克制与留白

---

### 主题 2：粉绿自然

**设计哲学：** 自然和谐 + 互补色平衡

**核心配色：**
```c
/* 粉绿自然配色 */
#define COLOR_POINT_PINK          0xFFD4A5A5u   /* 灰粉点 #D4A5A5 */
#define COLOR_POINT_PINK_DEEP     0xFFB88989u   /* 深灰粉 #B88989 */
#define COLOR_POINT_GREEN         0xFF9BB899u   /* 灰绿点 #9BB899 */
#define COLOR_POINT_GREEN_DEEP    0xFF7A9B77u   /* 深灰绿 #7A9B77 */
#define COLOR_LINE                0xFFE8E5E3u   /* 暖灰线 #E8E5E3 */
#define COLOR_LINE_ACTIVE         0xFF8B7E77u   /* 深棕灰 #8B7E77 */
#define COLOR_SURFACE_BG          0xFFFDFCFBu   /* 暖白面 #FDFCFB */
#define COLOR_SURFACE_FG          0xFFF7F5F3u   /* 米灰面 #F7F5F3 */
#define COLOR_SURFACE_HOVER       0xFFF1EDE9u   /* 浅棕灰 #F1EDE9 */
#define COLOR_TEXT                0xFF3D3935u   /* 深棕灰 #3D3935 */
#define COLOR_TEXT_DIM            0xFF71655Eu   /* 灰棕 #71655E */
#define COLOR_ACCENT_AMBER        0xFFC9B299u   /* 灰琥珀 #C9B299 */
```

**色彩角色：**
- **粉色** → "人"的元素：书签、收藏、个性化、温柔交互
- **绿色** → "系统"元素：安全、进度、成功、稳定反馈
- **交替节奏** → Logo（粉-绿-粉）、标签线（粉-绿交替）、浮动按钮（粉-绿-粉）

**特点：**
- 互补色和谐（低饱和度红绿）
- 温柔（粉）+ 安心（绿）
- 像春日樱花与新叶
- 亲和力强，情感共鸣

**适用场景：**
- 阅读、笔记、知识管理
- 创意、设计、艺术类工具
- 个人日记、心情记录
- 需要温暖、友好氛围的应用

**自然参照：**
- 春日樱花季（粉花 + 绿叶）
- 晨曦时分（粉橙天空 + 深绿树冠）
- 玫瑰园（粉花 + 绿茎）
- 中国山水的粉墙绿瓦

---

## 主题切换实现策略

### 编译时主题选择

运行 `win32/build.ps1 -Theme Elegant` 或 `win32/build.ps1 -Theme PinkGreen`。脚本同时设置几何外壳的 `TB_UI_THEME` 与正文的 `TB_RENDER_TEXT_COLOR`。外壳填色、DIB 初始背景和文档重建清带通过 `tb_ui_background()` 对齐。

主题的 C 定义以 `win32/geometric_ui.c` 为准。整数像素写作 `0xAARRGGBB`，在 x86 内存中按 BGRA 字节排列。界面小字使用单独的次要墨色，淡雅灰蓝为 `#646E7B`，粉绿自然为 `#71655E`。主题运行时切换仍在规划中。

### Win98 字体栈

复用 TimeBridge-AI 的 Noto Sans SC 子集、ANSI GDI 过采样及字形缓存。移植位于 `win32/ui_font/`，由 Win32 UI 线程管理，运行时混合走现有 SWAR。新增字号或文案先验证目标系统的字族选择、字形覆盖和回退，正文继续使用 Atkinson 字形接口。

---

## UI 结构设计

### 布局规格（1024×768）

```
┌────────────────────────────────────────────────────┐
│ 顶栏 (48px)                                         │  Logo + 导航 + 地址栏
├────────────────────────────────────────────────────┤
│ 标签栏 (40px)                                       │  标签 + 新建按钮
├────────────────────────────────────────────────────┤
│                                                    │
│ 内容区 (648px)                                      │  文档排版 + 滚动
│                                                    │
│                                                    │
├────────────────────────────────────────────────────┤
│ 状态栏 (32px)                                       │  状态 + 资源监控
└────────────────────────────────────────────────────┘
```

### 原生阅读界面

- 使用纸页图标标识内置页面。三个操作点构成同一个菜单按钮。激活标签通过底边区分。
- 右上角菜单在程序内绘制，右边缘与三点按钮对齐。菜单使用方角、1 px 边线、分组细线和主题悬停色，文字复用 UI 字体，快捷键右对齐。菜单使用独立的 224×176 像素 DIB，收起时从主画布恢复覆盖区。
- `about:reading` 的标题与正文共同滚动，标签栏与状态栏固定。正文支持 LF 分段。压测长文仅供自检构建。
- 普通网页链接的作者 CSS 单值像素圆角只影响正文，不改变浏览器外壳。按钮的填色、边线和鼠标命中须共享同一圆角轮廓，横向内边距既要可点也要可见。
- 加载期间显示加载进度，阅读时显示正文位置。CP936 环境的操作文案优先使用简体中文。
- 在线静态 HTML 的链接按钮首版支持不透明实色背景、边框颜色/宽度和水平内边距。Flex 三链接的文字、按钮占位、点击留白共享同一组行坐标；文字选区仍按原生正文坐标绘制。圆角、alpha/rgba/hsla、颜色变量、SVG 图标和垂直内边距未实现，不得将此子集描述为完整按钮/CSS 渲染。

### 点的尺寸规格
- 未激活：6px 直径
- 激活状态：8px 直径
- 悬停放大：10px 直径

### 线的粗细规格
- 普通分隔线：1px
- 重要边框：2px
- 激活强调线：2-3px

---

## UI 开发规范

### 1. 点（Point）的实现

#### 尺寸规格
```c
#define DOT_NORMAL     6  /* 未激活状态 */
#define DOT_ACTIVE     8  /* 激活状态 */
#define DOT_HOVER      10 /* 悬停放大 */
```

#### 渲染方式
- **预烘焙 Alpha 掩码**：生成 6×6、8×8、10×10 的圆形 Alpha 通道
- **SWAR 混合**：在 Win98 上使用位运算混合而非 SSE2
- **颜色应用**：
  - 淡雅灰蓝：点用 `#7A8B99`，激活用 `#5D7A8C`
  - 粉绿自然：Logo 交替使用 `#D4A5A5` 和 `#9BB899`

#### 应用位置
| 位置 | 尺寸 | 用途 | 淡雅灰蓝 | 粉绿自然 |
|------|------|------|---------|---------|
| Logo | 6, 8, 6 | 品牌标识 | 灰蓝 | 粉-绿-粉 |
| 标签指示 | 6 normal / 8 active | 标签状态 | 灰蓝/深灰蓝 | 粉/深粉 |
| 状态指示 | 6 | 进度/就绪 | 灰蓝 | 绿 |
| 资源条 | 2×2px 单元 | RAM/CPU 条 | 灰蓝 | 粉/绿交替 |

### 2. 线（Line）的实现

#### 粗细规格
```c
#define LINE_THIN      1  /* 普通分隔线 */
#define LINE_NORMAL    2  /* 重要边框、标签底线 */
#define LINE_THICK     3  /* 激活强调线（备用） */
```

#### 渲染方式
- **水平线**：`memset` 或 `BitBlt` 矩形
- **竖直线**：逐行循环写入
- **颜色应用**：
  - 淡雅灰蓝：普通 `#DDE1E6`，激活 `#4A5568`
  - 粉绿自然：普通 `#E8E5E3`，激活 `#8B7E77`

#### 应用位置
| 位置 | 粗细 | 用途 | 颜色 |
|------|------|------|------|
| 顶栏下边 | 2px | 主分隔 | LINE 颜色 |
| 标签栏下边 | 1px | 次分隔 | LINE 颜色 |
| 标签底线 | 2px | 激活标签指示 | LINE_ACTIVE 颜色 |
| 状态栏上边 | 1px | 底部分隔 | LINE 颜色 |
| 地址栏边框 | 2px | 控件边框 | LINE 颜色 |

### 3. 面（Surface）的实现

#### 层级结构
```
Surface BG（背景面）      —— 整个窗口底色
  └─ Surface FG（前景面）  —— 组件背景（标签栏、状态栏）
      └─ Surface Hover    —— 悬停时浮起
```

#### 颜色定义
**淡雅灰蓝：**
- BG：`#FAFBFC`（微灰白）
- FG：`#F4F6F8`（浅灰）
- Hover：`#EEF1F4`（更浅）

**粉绿自然：**
- BG：`#FDFCFB`（暖白）
- FG：`#F7F5F3`（米灰）
- Hover：`#F1EDE9`（浅棕灰）

#### 应用位置
| 位置 | 使用层 | 说明 |
|------|--------|------|
| 整体窗口 | BG | 1024×768 整屏底色 |
| 顶栏 | BG | Logo、导航按钮、地址栏背景 |
| 标签栏 | FG | 标签槽位背景（相对顶栏稍高） |
| 内容区 | BG | 文本排版区域 |
| 状态栏 | FG | 状态文本、资源条背景 |
| 悬停效果 | Hover | 导航按钮、标签槽位悬停时用 |

### 4. UI 组件规格

#### 顶栏（高度：48px）
```
┌─── Logo(16px) ───────┬─ Nav(120px) ─┬────── AddressBar(flex) ────────┬─ Actions(32px) ─┐
│ [•] [••] [•] TimeBridge   [←][→][↻]   [🔒] https://github... [⋮⋮⋮]  │
└──────────────────────┴──────────────┴────────────────────────────────┴─────────────────┘
```

**Logo 部分：**
- 3 个圆点排列（淡雅灰蓝 6/8/6px，粉绿自然粉/绿/粉）
- 右侧文字 "TIMEBRIDGE" 14px，间距 1px

**导航按钮：**
- 3 个 40×32px 按钮（←、→、↻）
- 分隔线 1px
- 悬停状态背景变 Surface FG

**地址栏：**
- 高度 36px，2px 边框
- 左侧安全标记 6px 圆点
- 文字 13px，前景色
- 右侧操作点（菜单）3 个 8px 圆点

**尺寸参数：**
```c
#define UI_TOP_BAR_HEIGHT       48
#define UI_TOP_BAR_PADDING      20   /* 左右内边距 */
#define UI_LOGO_HEIGHT          16   /* Logo 高度 */
#define UI_NAV_BTN_WIDTH        40
#define UI_NAV_BTN_HEIGHT       32
#define UI_ADDRESSBAR_HEIGHT    36
#define UI_ADDRESSBAR_BORDER    2
```

#### 标签栏（高度：40px）
```
┌─ TabSlot ──────────────┬─ TabSlot (new) ─┬──────────────── 空白 ─────────────────┐
│ [•] Reading Demo    ✕  │ [+]              │                                       │
└────────────────────────┴──────────────────┴───────────────────────────────────────┘
```

**标签槽位：**
- 高度 32px，最小宽度 180px
- 左侧状态点 6px（未激活）或 8px（激活）
- 中间标题文字 13px（单行省略号）
- 右侧关闭按钮（悬停显示）
- 底线 2px，激活标签用 LINE_ACTIVE

**新建按钮：**
- 32×32px 正方形
- 中心 "+" 符号或 6/8/6 点列

**尺寸参数：**
```c
#define UI_TAB_BAR_HEIGHT       40
#define UI_TAB_MIN_WIDTH        180
#define UI_TAB_SLOT_HEIGHT      32
#define UI_TAB_ACTIVE_LINE      2
```

#### 进度条（高度：2px）
```
┌─── 进度 ─────────────────────── 剩余 ────────────────────┐
│████████████████████░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░│
└───────────────────────────────────────────────────────────┘
```

**设计要点：**
- **居中不动**：2px 高度水平居中于标签栏下边
- **渐变色**：淡雅灰蓝 `#7A8B99→#5D7A8C`，粉绿自然 `#D4A5A5→#9BB899`
- **平滑过渡**：宽度变化用 100-200ms 过渡（视觉流畅）
- **加载动画**：加载中可选 3 点脉冲（·····→····· →····· 循环）

**状态映射：**
| 状态 | 显示 | 颜色 |
|------|------|------|
| 加载中 | 0-95% 随机增长 | 主题色 |
| 完成 | 100%，1s 后消退 | 主题色 |
| 失败 | 显示 10%，红色警告 | #E74C3C |

#### 内容区（高度：646px）
- 1024×646px 排版区域
- 背景 Surface BG
- 顶部边距 16px
- 两侧边距 32px
- 实际排版宽度 960px（准确定点计算）
- 在线正文按实际换行数决定是否显示滚动条。长页使用 12px 命中区、1px 轨道和 3px 主题色滑块。

#### 状态栏（高度：32px）
```
┌─ [•] READY ─┬─ 3,842 chars · 136ms ─┬─ PIII 933MHz · Win98 SE ─┬─ RAM 65% ─┬─ CPU 42% ─┐
│             │                       │                        │          │          │
└─────────────┴───────────────────────┴────────────────────────┴──────────┴──────────┘
```

**组件：**
1. **状态指示**：6px 圆点 + "READY"/"LOADING"
2. **统计信息**：字数、加载时间（逗号分隔）
3. **系统信息**：CPU 型号、OS 版本（右对齐）
4. **资源条**（右侧）：
   - RAM 条：宽 48px，高 2px，当前/总 百分比
   - CPU 条：宽 48px，高 2px，占用百分比
   - 超过阈值（>80% 或 >90%）时变红 `#E74C3C`

**尺寸参数：**
```c
#define UI_STATUS_BAR_HEIGHT    32
#define UI_STATUS_PADDING       20
#define UI_RESOURCE_TRACK_W     48
#define UI_RESOURCE_TRACK_H     2
#define UI_RESOURCE_ALERT_THRESH 80  /* 百分比 */
```

### 5. 交互反馈设计

#### 鼠标悬停
- 背景颜色变 Surface Hover
- 文字亮度 +10%（可选，不必实现）

#### 点击按下
- 背景颜色变 LINE_ACTIVE 透明叠加
- 实际测试时验证视觉反馈是否充分

#### 焦点指示（地址栏编辑框）
- 边框颜色变 LINE_ACTIVE
- 光标在文字内闪烁

#### 标签激活
- 底线 2px 变 LINE_ACTIVE 颜色
- 状态点放大到 8px

### 6. 渲染实现指南

#### 资产预加载
```c
/* 在程序启动时，一次性烘焙所有 UI 资产 */
bake_ui_assets();  /* 生成 ui_assets.inc，< 1KB */
load_dot_bitmaps(); /* 加载 dot_6px, dot_8px, dot_10px */
```

#### 分层绘制
```c
/* 窗口消息 WM_PAINT 时按顺序绘制 */
draw_top_bar();     /* 顶栏 + 导航 + 地址栏 */
draw_progress_bar(); /* 进度条 */
draw_tab_bar();     /* 标签栏 */
draw_content();     /* 正文（由 document 层负责） */
draw_status_bar();  /* 状态栏 + 资源条 */
```

#### 脏矩形更新
- **顶栏/标签栏/状态栏**：整行重绘（含分隔线）
- **进度条**：只重绘变化的宽度部分
- **标签高亮**：只重绘该标签槽位 + 底线
- **资源条**：只重绘条形部分

#### 色彩填充优化
```c
/* 淡雅灰蓝主题 */
static const uint32_t THEME_ELEGANT[] = {
    0xFF7A8B99,  /* COLOR_POINT */
    0xFF5D7A8C,  /* COLOR_POINT_ACTIVE */
    0xFFDDE1E6,  /* COLOR_LINE */
    /* ... 其他颜色 */
};

/* 粉绿自然主题 */
static const uint32_t THEME_PINK_GREEN[] = {
    0xFFD4A5A5,  /* COLOR_POINT_PINK */
    0xFF9BB899,  /* COLOR_POINT_GREEN */
    0xFFE8E5E3,  /* COLOR_LINE */
    /* ... 其他颜色 */
};

/* 运行时切换 */
#ifdef TB_THEME_PINK_GREEN
    const uint32_t* theme = THEME_PINK_GREEN;
#else
    const uint32_t* theme = THEME_ELEGANT;
#endif
```

### 7. Win98 适配细节

#### 字体处理
- 使用 Noto Sans SC 子集（由 Win32 UI 线程管理）
- 顶栏 / 标签栏：13px 中等粗细
- 地址栏 / 状态栏：11-13px
- 阿拉伯数字使用等宽字体（便于对齐资源数值）

- 普通 HTML / 在线文本阅读使用独立 20 px 正文字体。原生 EDIT 负责换行和选区坐标，正常可见文字使用 4 倍过采样与共享字形缓存。

#### DPI 缩放
- Win98 通常 96 DPI，不需要缩放
- 若目标机使用 120 DPI，则所有 px 乘 1.25（后续优化）

#### 色深兼容
- 生成 32-bit BGRA 图像（本地 DIB）
- 若屏幕色深为 16-bit，由 GDI 自动转换
- 预测延迟 < 50ms（可接受）

---

## 骨架预渲染流程

### 1. 生成阶段（现代主机）
- 在 Chrome / Edge 中打开 `design/skeleton-elegant-gray.html`
- 使用 Puppeteer + Sharp 渲染为 1024×768 32-bit BGRA BMP
- 保存为 `demo/ui_skeleton_elegant.bmp` 和 `demo/ui_skeleton_pink_green.bmp`

### 2. 烘焙阶段
```bash
# 转换 BMP 为 C 数组
python demo/bmp_to_c_array.py \
    demo/ui_skeleton_elegant.bmp \
    > demo/ui_skeleton_elegant.inc

python demo/bmp_to_c_array.py \
    demo/ui_skeleton_pink_green.bmp \
    > demo/ui_skeleton_pink_green.inc
```

### 3. 集成阶段
```c
/* 在 win32/timebridge_win32.c 中 */
#include "demo/ui_skeleton_elegant.inc"

void draw_skeleton(uint32_t* dib, int theme) {
    if (theme == THEME_ELEGANT) {
        BitBlt(dib, 0, 0, 1024, 768, 
               (void*)ui_skeleton_elegant_data, ...);
    } else {
        BitBlt(dib, 0, 0, 1024, 768,
               (void*)ui_skeleton_pink_green_data, ...);
    }
}
```

### 4. 动态内容覆盖
```c
/* 骨架绘制完毕后，在上面覆盖动态内容 */
draw_dynamic_tabs();      /* 标签标题、关闭按钮 */
draw_progress_value();    /* 进度条宽度 */
draw_status_text();       /* 资源数值、ETA */
draw_content_text();      /* 正文排版结果 */
```

---

## 烘焙资产清单

### 启动屏幕（Splash Screen）

`design/splash-elegant-gray.html` 和 `design/splash-pink-green.html` 已由 `win32/geometric_ui.c` 原生绘制。两套主题沿用 1024×768 居中布局、12/16/12 px 标志圆点、4 px 渐变进度条和初始化、系统、内存状态卡。

首帧在启动文档工作线程前呈现。预加载期间按正文已处理字节更新进度，以实际耗时估算剩余时间。首屏就绪后复用同一块 DIB 切入浏览器。HTML 中的 3 秒是设计稿演示时长。

### 浏览器骨架（Skeleton）

**用途：** 完整的浏览器 UI 框架（顶栏、标签栏、内容区、状态栏）

```
skeleton-elegant-gray.html    → skeleton_elegant.bmp（淡雅灰蓝骨架）
skeleton-pink-green.html      → skeleton_pink_green.bmp（粉绿自然骨架）
```

**结构：**
- 顶栏（48px）：Logo、导航、地址栏
- 标签栏（40px）：标签、新建按钮
- 进度条（2px）：加载进度（非居中）
- 内容区（646px）：排版结果
- 状态栏（32px）：状态、资源监控

### 圆点掩码（Alpha）
```
dot_6px.inc   - 6×6px 圆形 Alpha 掩码数组（36 字节）
dot_8px.inc   - 8×8px 圆形 Alpha 掩码数组（64 字节）
dot_10px.inc  - 10×10px 圆形 Alpha 掩码数组（100 字节）
dot_12px.inc  - 12×12px 圆形 Alpha 掩码数组（144 字节）
dot_16px.inc  - 16×16px 圆形 Alpha 掩码数组（256 字节）
总计：600 字节，由 `demo/bake_ui_assets.py` 生成到 `demo/ui_assets.inc`
```

### UI 骨架 BMP（1024×768×4 = 3MB）

**转换为 C 数组：**
```
skeleton_elegant.inc      - 淡雅灰蓝骨架 C 数组（3MB）
skeleton_pink_green.inc   - 粉绿自然骨架 C 数组（3MB）
```

此处的骨架位图属于独立规划。当前启动屏使用几何绘制与圆点遮罩。

---

## 下一步开发优先级

### 当前主线 · 未知站点的本机 HTML/CSS 排版

验收原则：给 TimeBridge 一个开发时从未见过的网址，只要页面用的是已支持的 HTML/CSS，就应当不改代码、不加域名规则，也能在 Win98 本机排对。现在定下原则，每批能力分别验收，不等标准全覆盖。百度、MDN 等已知页只算回归；站点入口特例、模板或主机预渲染不算通用兼容证据。

- 第一批目标：普通 `body` 无需 `article` 或已知选择器也能排版；块/行内混排、标题段落、列表和定义项、链接与保留空白的代码。选择、点击和返回位置与同一份排版数据一致。
- 第一批已交付显式 `body` 普通文档流及 512 个有界语义片段，继续使用正文 EDIT 的折行/选区索引。标题/术语加粗、代码区分、链接可点；不等于已支持作者 CSS。双主题桌面窗口回归与 Win98 SE 未知页盲测分开记录。
- 作者 CSS 初版：仅在无站点规则的普通静态正文路径启用；直接子级 `head > style` 与行内声明在导航阶段处理，滚动/重绘不得重新解析 CSS。分开记录内嵌、外链、盒模型及来宾验收，支持范围以 `win32/README.md`「本机作者 CSS：第一批」为准。
- 作者 CSS 第二批已接入：文档头中的外链与内嵌表按文档顺序处理；每次导航去重下载，不去除重复引用的层叠效果。后代与直接子元素选择器可混用，最多三段，用固定祖先位集，无 DOM；每页清空传播掩码。跨源 HTTPS 与同源 `@import` 的支持范围见项目状态。来宾与物理机证据仍单独记录。
- 盒模型第一批：独立静态正文支持共同单栏的横向 content-box，导航阶段求共同容器链，交给原生 EDIT 的格式矩形折行；不许靠填充空格或插入显示用换行模拟栏宽。不可把一个兄弟块的几何套在整页；字号、盒边界、可见像素、选区和链接命中要分别核对。纵向盒模型仍待实施。
- 盒模型第二批：普通静态文字文章的上下兄弟块、嵌套块按自己的宽度折行；导航时用一个临时 EDIT 测量，滚动、命中与跨块选区查同一份软行坐标，原文不插分隔符。不为每段创建窗口。遇已加载图片、保留制表符或行表超限，整篇回退共同栏宽。验收必须检查退出内层后的正文和页脚，不只量第一段。
- 文档阅读：普通 HTML、Markdown、纯文本共享单工作线程的大响应缓冲（2 MiB）；不可扩大所有页面包或图片对象。区分源响应和可见正文预览上限。HTML 表格与 Markdown 表格共用有界测宽、选区坐标与主题线色，不以域名匹配。
- 中文软断行：静态正文由 EDIT 按原文选择断点；Win98 中文 ANSI 使用 CP936 字节索引，Unicode EDIT 使用 UTF-16 单元索引。不得插隐藏字符、改样张或移位链接来避让标点。窄栏须同时回归第一段行首、末段孤立句号、跨行拖选及第二行链接命中。
- 再接作者样式：先限定 CSS 来源、选择器、属性和值，验收样式优先级、继承与常用盒模型，再扩展图片、表单、表格和更复杂布局。内置阅读规则不等于支持同名的网页 CSS；普通浏览不能照搬阅读模式的导航隐藏规则。
- 本机静态 Flex 接入 `flex-basis`、常用 `flex` 简写和双项正剩余空间分配。来宾复测百分比基准、零基准、显式及简单中英文自动最小宽度、加权收缩、溢出纵向回退、栏内图片及续行链接。在 `PROGRESS.md` 记录整数舍入与参考浏览器的差值。
- 本机 `flex-wrap: wrap` 在有界项目数内逐行排版。来宾需检查行间距、行间空白命中、按键跨行和后退。单个 Flex 行的所有栏应同时进入首屏或续排快照。三栏验收需核对各栏独立高度、第三栏链接与换行后的起点。
- 本机静态 Grid 复用双栏几何，支持两条显式轨道和两次固定重复。来宾验收需核对轨道定位、窄宽回退、栏内图片与后退位置。连接超时提供分阶段诊断，仓库原站的网络可达性与布局情况记录在 `PROGRESS.md`。
- 本机作者 CSS 在预排版阶段识别可证明为空的矩形裁剪。跳过正文及素材登记时保持兄弟选择器语义。能识别但无法绘制的裁剪形状参与级联并保留阅读内容。当前范围及验证见 `PROGRESS.md`。
- 每批在看盲测样本前冻结支持范围（含资源与内存上限）及签名 EXE。用相同视口、字体、默认样式比对参考排版，检查行列、换行、边界、颜色与命中区域，不强求字体抗锯齿逐像素相同。用未参与开发的页面（域名未命中规则，无转换器）在 Win98 SE 来宾验收；只改 URL 不算新样本。已声明支持却失败的组合算缺陷，不能事后缩小口径。

### Phase 1 · 静态 UI 骨架

- [x] 烘焙 6、8、10 px 圆点，渲染顶栏、标签栏和状态栏。
- [x] 接入现有 Win98 字体栈，编译并在现代 Windows 自检两套主题。
- [x] 独立设置正文与状态栏的重绘范围，回归滚动和首屏恢复。
- [x] Windows 98 SE 中文 VMware 验证淡雅灰蓝静态外观、字体和首屏排版。
- [ ] 在 Pentium III 目标机验证新版启停、滚动和性能。

### Phase 2 · 交互实现

- [x] 标签新建、切换、关闭，以及各标签的历史和滚动位置。
- [x] 地址栏原生编辑控件、焦点与内置地址提交。选区底色使用淡雅灰蓝 `#C9D7E3` 或灰粉 `#EACFCF`，选中文字沿用主题正文色。编辑态整段文字复用同一套过采样字形，选区切换只改变底色。
- [x] 前进、后退、刷新、菜单、键盘快捷键、鼠标悬停和按下反馈。
- [x] 两套主题通过桌面消息级自检。
- [x] 用户确认 Windows 98 SE 离线交互验收通过。

### Phase 3 · 动态内容

- [x] 动态地址栏文本与编辑状态。
- [x] 内置页面标签标题及截断与省略号。
- [x] 双主题启动屏及实际加载进度。
- [ ] 状态栏资源条实时更新。
- [ ] 加载中的三点脉冲效果。

### Phase 4 · 网页预渲染与槽位加载

- [x] `about:folio` 打通了本地 HTML、主机布局、编译期网页资源和 Win32 客户端。正文与链接使用同一份 1024 px 文档坐标，客户端只进行视口平移。
- [x] 主机按现有 Atkinson 字库的实际字形宽度换行。客户端按导出的词坐标使用同一字库绘制。标题、插图和装饰使用按行去重的灰度遮罩，显示颜色由客户端主题决定。
- [x] 两主题的首屏、页尾及链接命中区与主机参考一致。滚动仅解码新露出的行，随机跳转与整屏重建做逐像素回归。
- [x] 粉绿主题 `about:folio` 已通过 Windows 98 SE 中文 VMware 显示验证。[86% 阅读进度截图](output/folio_win98se_vmware_pinkgreen.png)
- [x] 用户确认 Win98 SE 离线导航交互通过。[页尾截图](output/folio_win98se_interaction.png)
- [ ] Pentium III 933 MHz 到货后测量整屏及增量绘制耗时。
- [x] 已接通在线 `.tbp` 布局与 SHA-256 素材，两套主题通过跨页共享、重启复用、版本更新和错误摘要回归。
- [x] Win98 SE 来宾已验证两张在线图文样张、跨页素材复用、后退恢复页尾和浏览器重启后的磁盘缓存复用。[用户验收记录](PROGRESS.md)

- [x] 普通静态文章支持现代主机即时转换。Win98 地址栏通过配置启用，慢加载时在正文区复用启动屏的三点标志、渐变进度条和状态卡，以已就绪素材槽计数和实际耗时显示 ETA。双主题已通过现代主机真实窗口回归。
- [ ] 在 Win98 SE 来宾验收普通中文 HTML 即时转换与地址栏选区配色。

- [x] 声明同页定时刷新的 HTML 在现代主机重新预渲染，Win98 候选于后台校验版本、复用素材并局部重绘。双主题已在现代 Windows 验证。
- [x] 用户在 Win98 SE 来宾确认实时比分自动切换正常。
- [x] 用户在 Win98 SE 来宾确认比分更新后画面仍停在页尾。
- [x] 现代主机执行已配置只读 H5 页的 JavaScript、保持同源 WebSocket，复用未变内容块。动态页面沿用现有 Win98 页面包和素材协议。样张及双主题窗口回归通过。
- [x] 本机阅读首版可从普通 UTF-8 HTML 建立文字槽、执行经典内联脚本、按变化写入阅读控件。Win98 SE 来宾已验证粉绿版关闭静态服务器后继续回放。空动态段落分隔与中文文字槽位置修复已通过双主题桌面窗口回归，来宾截图已验证回放 27 与后文分行。粉绿版 20 px 正文观感与动态回放已通过 Win98 SE 来宾验收。物理机计时待完成。
- [x] 本机静态图文首版：同源首图及直接 JPEG/PNG 导航。按阅读框选解码倍率，半尺寸走整数 SWAR，其他比例走行式面积滤波。预合成使用当前主题底色；不在滚动或 `.tbp` 显示路径重采样。双主题桌面像素回归通过；粉绿版 Win98 SE 来宾已验收 4000×3000 JPEG 直接导航和 320×240 显示，同时通过 1215×479 内联透明 PNG 缩半及奇数边缘验收。PIII 实机计时待测。
- [x] 非文章首页以百度为首个样本。百度 HTTPS 首页/简版及其 `/s` 查询在转换器之前选路，不向转换器转交搜索词。独立模式展示源 HTML 的横排导航、同源彩色 Logo 和可提交的单输入 GET 搜索框。验收分别记录首页、搜索请求和结果正文；页面包继续使用原灰度协议。
- [ ] Win98 SE 来宾复测百度独立首页的颜色、导航和中文表单提交；不把现代宿主窗口截图计作来宾验收。
- [x] 本机静态文章规则首版：开发机将阅读 CSS 子集及站点选择器编译为只读表，Win98 从原始 HTML 提取正文、目录、代码段和最多四个同源插图；不在滚动时解析 CSS。双主题桌面回归通过；MDN 中文两篇原站可读，维基仅 HTML 快照验证，阮一峰仅模板验证。
- [ ] 在 Win98 SE 来宾验收新版独立文章阅读的目录、插图和历史恢复；PIII 实机测首屏耗时及内存。
- [x] 独立阅读模式已接入一条同源只读 WS/WSS：后台接收，小消息有界合批，前台按序执行 JS 并提交变化文字槽。双主题签名版已通过现代 Windows 窗口测试，不依赖转换器。
- [x] Win98 SE 来宾 `local-ws.html` 的本机同源 WS 手动推送通过：开页后输入 `9 10`，来宾显示 `9 : 10`。
- [ ] 来宾复测 WSS 与断开后的表现；Pentium III 到位后测空闲 CPU 和更新延时。
- [ ] 在 Win98 SE 来宾验收主机辅助 WebSocket 比分页的首屏、自动更新和页尾保持。物理机到位后记录冷启动、热缓存及增量绘制测量。


### Phase 5 · 在线导航与网络层

- 普通导航按编码后完整 URL 限 8192 字节；地址栏、搜索、重定向和历史不得静默截断。TBP1/TBP2 包内引用仍按旧记录长度读取。
- [x] 地址栏支持 HTTP 和 HTTPS。Winsock 和 mbedTLS 在后台执行 IPv4 连接和 TLS 1.2 证书校验。
- [x] 支持 HTTP GET、分块及定长响应、按关闭定界的响应、重定向、下载字节反馈和文本阅读视图。
- [x] 现代 Windows 完成公网 HTTPS 与本地 HTTP/HTTPS 地址栏回归，覆盖实际链接、后退和请求替换。
- [x] 用户在 Windows 98 中打开 HTTPS 示例页并看到在线正文。证书错误路径已在现代主机回归。

### Phase 6 · 本机视频播放（正式项目范围）

本阶段必须遵循 [`TimeBridge-Video-Design.md`](TimeBridge-Video-Design.md)。先完成本机文件输入的 H.264 + AAC-LC、init + fMP4 样片切片，再扩展到直接 HTTP(S) 输入；不要把网页正文缓冲区、页面包缓存或站点脚本当成媒体管线。阶段状态与证据写入 `PROGRESS.md`。

- [ ] 盘点可用于 Win98/i686 的解复用、AVC、AAC 和音频/显示输出实现；以许可证、C99/工具链兼容性、内存上限及无 SSE2 为筛选条件。不得仅因开发机能编译就认定 Win98 可用。
- [x] vendored Ittiam `libavc` generic-C 解码源码及 Apache 2.0 许可，固定来源 commit `4688f435f8760c7817a97cf000c22e514e97f782`。`tools/build_libavc_generic.ps1` 构建 52 个 PE-i386 对象，关闭 MMX/SSE 代码生成并审计反汇编；构建、ISA 配置和一个固定样本的 API/Win98 解码结果另见后续两条，不证明广泛码流兼容、生产播放或播放性能。
- [x] 新增 `tests/test_avc_decode.c`，通过 libavc generic-C API 解码固定 fMP4 样本：回调分配上限 24 MiB，解码输出池与显示面各自上限 8 MiB，最多 16 个显示面；逐帧比较 30 张 YUV420P 输出的顺序、尺寸与像素，显式 flush/drain，并重复创建销毁两轮。本机签名测试通过，实测回调峰值 7,367,633 B；`tests/check_avc_decode.ps1` 记录构建与 ISA 审计。
- [x] Win98 SE AutoDebug 任务 `J0000016-d2ad55a58ee92a3567196e1f7526e7f8` 使用与签名构建 SHA-256 一致的 EXE 实际运行；回传 `exit=0`、`status=ok` 和 30 帧 YUV420P 逐像素匹配日志，回调峰值 7,367,633 B。
- [x] 用固定提交的外部 FAAD 3.0.1 候选验证 AAC-LC 原始包解码：`tests/check_aac_decode.ps1` 直连 fMP4 文件会话与有界队列，覆盖连续及跨环尾包、两轮 PCM 对拍和逐个分配失败回收。Win98 SE 任务 `J0000018-aba947629edb4e3e5b8891328e57070f` 回传最大采样差 1、分配池峰值 41,136 B、解码时零新增分配。仅为固定样本自检，未进入普通浏览器构建。
- [x] `win32/wave_audio.c` 提供四块固定 PCM 缓冲及 `waveOutGetPosition` 主钟，禁止用提交字节冒充播放进度。使用 `tests/check_wave_audio.ps1` 验证已播放位置、暂停、reset 和 20 次排队退出；`tests/check_aac_decode.ps1 -WaveOut` 让 AAC 直接写设备缓冲。现代 Windows 设备已通过，未进入浏览器发布构建。
- [ ] Win98 SE 当前来宾 waveOut 枚举为 0，设备打开失败；时钟算术通过不等于出声。来宾声卡可用后重跑两个探针，后续仍需音画同步、浏览器界面与音频输出验收。
- [x] `src/video_pixels.c` 提供 I420 到 BGRA 的定点 C 基线，`src/video_timing.c` 按归一 PTS 及帧时长作早到等待/过期不转换。`tests/check_video_present.ps1` 在现代 Windows 和 Win98 SE 对拍固定 AVC 样本及 GDI DIB；Win98 任务 `J0000022-a8574e16e077e67790928257c842920e`。仅证明单视频测试探针；不能宣称接入浏览器、支持任意 B 帧重排或通过音画同步。
- [x] `src/media_avc.c` 从有界队列逐 AU 解码，非共享模式只使用一张调用方 I420 输出面；用固定的时间记录按解码器标签恢复 PTS。签名视频探针的 Baseline、Main Profile B 帧和跨环尾路径通过开发机及 Win98 SE 对拍（任务 `J0000023`、`J0000024`）。尚无生产版浏览器播放、音画同步或 PIII 性能结论。
- [x] `src/media_local.c` 将有界文件两轨接到同一媒体会话，`src/media_aac.c` 接入可选 FAAD 候选，设备 PCM 播放位置驱动 PTS。`tests/check_aac_decode.ps1 -LocalAv -Device` 在现代 Windows 真设备通过两段样片、暂停和取消；来宾 `J0000025` 通过同一程序的确定性模拟输出，不是来宾出声验收。普通浏览器构建仍未启用媒体链路。
- [x] `LocalVideoDev` 开发变体把本地 fMP4 接入浏览器拥有者窗口，工作线程独占文件和设备。提交小窗 DIB 时不重绘正文；GDI 刷新后才归还当前面。暂停与关闭不在界面线程等设备；驱动未归还时不释放 PCM。改动时运行 `tests/local_video_window.py` 和 `tests/check_aac_decode.ps1 -Player`。来宾 `J0000044` 只验收无音频设备时提示并恢复宿主；`VEN_1274&DEV_1371` 已枚举但无驱动绑定，不能记为正向播放。普通 Reader 仍不含 FAAD。
- [x] 独立探针的 fMP4 范围源与普通文件共用 `TbMediaSource` 解复用，HTTP 206 绑定强 ETag/长度，跨度超窗直接进固定分片，不把视频存进 `TbWebPage`。开发机 HTTP/TLS 和来宾 HTTP 已对拍（`J0000046`）。修改时跑 `tests/build_media_http.ps1`、`tests/media_http_transport.py` 与 `tests/check_fmp4_demux.ps1`；篡改、截断和取消不得发布部分分片。接口还不能并行使用全局取消谓词；未接入正式播放器，不能表述为来宾网络播放。
- [ ] 补足畸形 NAL/截断/失败清理覆盖，并核算媒体分配与浏览器常驻内存的合计预算。
- [ ] 建立短小、可再分发且有明确授权的测试片；记录编码参数、参考解码结果和校验值，覆盖帧序、裁剪、颜色矩阵、音频样本数、截断和取消。
- [x] 完成无堆分配的 ISO BMFF 基础 box 游标：支持 32/64 位长度、UUID、size=0、子区间边界和每游标 4096 个 box 上限；超 4 GiB 盒和截断输入拒绝。`tests/check_isobmff.ps1` 与 Win98Smoke 集成同一组回归。
- [x] fMP4 首批 init/fragment 提取：固定最多 8 条轨、16 个 mdat、1024 个样本；识别 track ID、handler、codec fourcc、timescale、trex 默认值，并提取显式数据偏移、DTS/PTS、时长、大小和 flags。拒绝未支持的 flag、隐式基址/首 run 偏移、溢出、截断和不在 mdat 内的样本。回归：`tests/check_fmp4_demux.ps1`；Smoke/Win98Smoke 内嵌同一合成用例。
- [x] Win98 SE 来宾通过自主调试入口实际执行上述解析器回归；调试日志必须包含 `fmp4 init and fragment self-test passed`，单有进程退出码不算该项证据。
- [x] H.264 样本入口解析 `avcC` 并验证 SPS/PPS 的有界长度表，保留 init 缓冲配置偏移，不复制参数集。High Profile 扩展字段、SPS 解码参数和播放准入尚未实现；签名 i686 单测与 Win98 SE AutoDebug 日志回归通过。
- [x] AAC 样本入口解析 `mp4a/esds/AudioSpecificConfig` 的 AAC-LC 配置，仅接受单/双声道、8–96 kHz 并核对 SampleEntry；配置引用 init 缓冲，不复制或分配。AVC + AAC 双轨合成回归含畸形描述符拒绝，Win98 SE AutoDebug 日志通过。
- [x] 单个 fragment 的多轨样本按精确 DTS 排序；样本附带源 timescale，原位 heapsort，最多 1024 项，不分配排序缓冲。跨 timescale 亚毫秒顺序及零 timescale 拒绝有回归，Win98 SE AutoDebug 通过。
- [x] 实现调用方预分配存储的逐轨有界样本队列：批次原子入队，限制字节、描述符和 DTS 连续媒体时长，检测跨调用 gap/overlap；环绕样本以双段只读视图出队，不做拼接；配对初始化把音视频分区到精确共享 pool，拒绝分区总量不等于池容量。桌面与 Win98 SE 回归通过。
- [x] 媒体缓冲会话接受预分配的合计 1 MiB 或显式选择的 2 MiB 压缩池；交错 fragment 样本跨双轨原子提交。起播和补给分别按实际排队时长调度；达到高水位却未满足起播时，向调用方报告起播阻塞。用 `tests/check_fmp4_demux.ps1` 和 Win98 SE AutoDebug 日志 `media dual-track buffering self-test passed` 验证；本轮使用 1 MiB。
- [x] 使用可复现色条和正弦波样本验收本地 fMP4 文件入口。文件单步读取一组 `moof`/`mdat`，双轨缓冲满时保留已解析分片，永久超限或截断时终止。开发机与 Win98 SE 读取的 5 个分片、30 个 AVC 与 109 个 AAC 压缩样本与参考比对一致。
- [ ] 将文件读取会话接入解码、输出与播放生命周期；分离本地文件回归与解码画面/PCM 对拍。生产构建尚未接入媒体会话。
- [ ] 打通本机 H.264 + AAC-LC 有声播放、暂停、退出并返回原阅读页；所有会话有代号，迟到回调不得影响新页面或标签。
- [ ] 在 Win98 SE 虚拟机检查声画、暂停恢复、标签/返回、资源回收和错误提示。虚拟机结果不作为 PIII 性能结论。
- [ ] 其后才实现直接 HTTP(S) 媒体读取、Range/重定向校验及所测站点适配；最终按设计文档验收授权直连 B 站样本。网络/站点限制必须如实报告。
- [ ] PIII 933 MHz / 128 MB 的 25 fps、CPU、音频下溢、A/V 同步等性能门槛待实机条件具备后测量；不得从桌面或虚拟机推算通过。

---

## 技术约束（不可违反）

### 硬件限制
- CPU：Pentium III 933MHz（SSE1 / MMX，**无 SSE2**）
- 内存：128 MB
- 屏幕：1024×768

### 代码约束
1. 主体使用纯 C99，禁止 C++/STL。像素内核允许在独立的 `src/pixel_x86.S` 中使用 i686 整数汇编和 MMX。
2. 排版/渲染路径禁止 `malloc/free`（预分配）
3. 排版与渲染禁止 `float/double`，使用 16.16 定点。嵌入的第三方 JS 解释器使用其语言数值语义。
4. 禁止构建完整 DOM 树（流式状态机）。横排阅读栏保留原文索引顺序，各自累计行高；绘制、命中和选区复用相同的本机布局。首屏／续排不得发布半个横排组。
5. 以 MMX 为开发基线。MMX 混合使用前验证 CPUID 支持，短字形行和无 MMX 的 CPU 走 C SWAR。两条路径的舍入和目标 Alpha 字节一致，MMX 返回前用 `EMMS` 恢复 x87 状态。所有构建禁止 SSE2。

### 构建参数
```bash
gcc -std=c99 -O2 -Wall -Wextra -Werror -pedantic -march=i686 -mno-sse -mno-sse2 -mno-mmx
```

`win32/build.ps1` 省略 `-Pixels` 时使用 MMX，产物带 `-MMX` 后缀。`-Pixels C` 用于纯 C 对照，`-Pixels X86` 用于单独验证汇编搬运。上述编译器参数适用于所有构建，MMX 仅在独立汇编文件中启用。汇编构建需通过逐像素差分和 Win98 SE 复测，目标机数据记录在 `PROGRESS.md`。

---

## 设计文档索引

| 文档 | 描述 |
|-----|------|
| `design/proposal-f-geometric-elegant.html` | 淡雅灰蓝配色 HTML 预览 |
| `design/ELEGANT-COLOR-SCHEME.md` | 淡雅配色详细说明 |
| `design/proposal-g-pink-green.html` | 粉绿自然配色 HTML 预览 |
| `design/PINK-GREEN-SCHEME.md` | 粉绿配色详细说明 |
| `design/GEOMETRIC-DESIGN.md` | 几何设计语言完整文档 |
| `design/UI-PROPOSALS.md` | 早期方案对比（A/C/D/E） |
| `PROGRESS.md` | 当前进度、验证记录和待验收项 |
| `HANDOVER.md` | 固定页眉阶段交接与真机排障历史 |
| `WIN98-AUTO-DEBUG-DESIGN.md` | Win98 自主测试、截图取证、CAB 回传及虚拟机恢复设计 |
| `TimeBridge-Video-Design.md` | 视频播放范围、媒体管线、性能约束和分阶段验收 |
| `win32/README.md` | 构建和自检入口 |
| `RENDERER_README.md` | 早期渲染器说明 |

---

## 项目价值主张

**TimeBridge 不是"因为硬件差所以简陋"，而是主动选择的设计立场：**

- 点线面几何抽象 → 对包豪斯/康定斯基的致敬
- 低饱和度配色 → 对莫兰迪/侘寂美学的回归
- 纯 C99 + 定点 + SWAR → 对像素艺术的尊重
- 在 2026 年为 1998 年硬件设计软件 → 对经典计算机时代的敬意

**这是一场美学实验，也是一次技术挑战。**

---

## 维护规则

新生成的项目 EXE 必须通过 `win32/signed_build.ps1` 完成签名和验签。主机自检用 `win32/run.ps1` 按发布者指纹验签后运行。

1. 所有 UI 相关的设计决策记录在此文档
2. 配色方案变更需要更新两套主题的 C 定义
3. 新增主题需补充文化参照和适用场景说明
4. 每轮交付更新 `PROGRESS.md`，分别记录源码、编译/自检和真机证据。阶段变化时同步本文件
5. Win98 真机结果记录构建文件、硬件、测试动作与截图或日志
6. 当前以 Win98 SE 虚拟机作为功能验收环境；P3 实机测试后置。每次报告明确区分桌面自动化、来宾行为与实机性能，不可互相替代
7. 不得把视频设计、播放器原型或媒体文件下载称为视频播放已实现；须分别证明解复用、音视频解码/输出、暂停退出生命周期及 Win98 来宾运行
8. 未知站点验收先冻结支持范围并使用无站点规则的样本；失败时修实现，不能事后缩窄已声明的能力范围以制造通过
9. 当前目标和后续每一批验收完成后都继续扩大网页兼容性；以陌生页面驱动通用 HTML/CSS/JS 能力迭代，不默认增加站点规则。每批都要保留正确性、性能和内存预算回归，并在 `PROGRESS.md` 记录样本、环境、结果、证据与未支持边界；完成一批后明确下一批目标

---

**最后更新：** 2026-12-08
**SVG 回归：** 根元素和分组的 `clip-rule` 必须沿状态继承，局部声明覆盖祖先；裁剪路径及子形状继续使用各自声明覆盖继承值。改动时运行 `tests/check_image.ps1`（包含根 `evenodd` 孔洞和分组 `nonzero` 覆盖），并用 `tests/reading_windows_autodebug.py --go --guest` 验证 Go 页脚 SVG 可见像素及 Back。解码日志本身不构成图像显示验收。
**阶段状态索引：** 具体已交付内容、最近测试及未完成项以 `PROGRESS.md` 最新日期条目为准。浏览器主线是通用 HTML/CSS 本机排版；JavaScript/WebSocket 有限子集继续补齐。Win98 SE 的长文验收已覆盖 Python 文档目录、章节链接、Go Packages 和 Project Gutenberg 原站续读、预览外普通锚点、源版本变化及 Back 像素对拍。普通长文可按每段 28,000 B 预算续读，保留纯色背景祖先与零间距纵向 Flex 的父盒。没有安全切点的复杂布局仍走可读预览。顶部对齐的自然高度双栏现可提前发布视口范围。`argparse` 保存页在来宾的首轮发布从 948 行降到 63 行，续排完成后为 965 行且几何摘要一致。续排复用两栏已测行，将余下测量分批交还界面，并在读者滚动时保持已经发布的坐标。继续扩大陌生原站长页覆盖，检查复杂结构的切段边界、图片资源和首屏成本。媒体本地 fMP4、有界双轨队列及固定样本 H.264/AAC-LC 解码均有 Win98 SE 来宾证据；网络直链播放仍在独立开发构建，16 秒受控 HTTP 单轨 AVC 已持续对拍。真实出声、音画同步、长时公网视频、B 站样本和正式发行尚未验收；来宾 HTTPS 媒体传输探针不等同于浏览器内声画播放。Windows 98 SE 虚拟机负责当前功能验收，Pentium III 实机性能验收暂缓。本轮明确范围完成后仍按陌生网页和通用标准缺口持续迭代，以性能、内存回归约束实现；项目进度按可验收批次滚动记录，不把阶段完成表述为浏览器全面兼容。


