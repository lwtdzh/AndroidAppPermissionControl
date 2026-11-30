# 公考雷达和中国移动启动对照 · 2026-11-30

两款应用都没有通过模拟器验收。公考雷达在测试中分别提示 Root 和模拟器，中国移动在 Google Play 正式镜像上显示模拟器告警后退出。用户随后授权只在已 Root 的 vivo 上排查和验收，以下保留模拟器对照，并追加真机调查。

两项问题已在授权 vivo 上通过本轮验收：**0.4.15 最终候选已安装**。中国移动完成“首页 → 服务大厅 → 首页”，公考雷达在 **lwtclash 持续开启** 时完成“首页 → 公告列表 → 公告详情”。最终 APK 的六项 64 组合及相关检查共 79 项通过，模拟器已恢复并停止。下文保留之前无代理阶段的调查，最后追加实际代理开启后的调用证据和修复结果；历史 APK 的检查不计入最终 79 项。

## 测试用的安装包和环境

只使用 **ScreenshotShield_API36 / emulator-5584 / ARM64**。第一套是历史测试磁盘的独立副本，带 Magisk、Vector 和 AppStateShield 0.4.14。设备上的模块 SHA-256 与仓库里的 0.4.14 APK 一致：`8aecb5b8272f59cbe19b5415385655bbe353a6a2db88473ea0636aae2087f103`。第二套用 Android 16 AOSP SDK 原厂 **userdebug** 镜像，含系统自带的 `/system/xbin/su`。第三套用 Android 16 **Google Play ARM64** 官方镜像（修订 7），设备读回 `ro.build.type=user`、`ro.build.tags=release-keys` 和 `ro.debuggable=0`，Play 商店已安装。后两套均未装 Magisk、Vector 或模块。

三套模拟器在启动目标应用前都没有配置 Android 全局 HTTP 代理、代理主机或 PAC。模拟器测试没有登录账号。测试用的三套模拟器均已停止，原始备份未被覆盖；真机操作和结果见下文。

| 应用 | 版本和来源 | APK SHA-256 |
|---|---|---|
| 公考雷达 | [豌豆荚 6.7.8.1](https://m.wandoujia.com/apps/7700507)，`com.maidu.gkld` | `a36b991e0d9d8c1f4b9400c95ed2c993948cfec590f2546c801aae2849f37c76` |
| 中国移动 | [中国移动下载站 12.1.1](https://res.app.coc.10086.cn/downfile/apk/CM10086_android_V12.1.1_2026052110357438.apk)，`com.greenpoint.android.mc10086.activity` | `7fb4154a43ecca8ca57532d107e1573cf5f99db1bf3c4f6bf85aab399e181594` |
| 中国移动 | [豌豆荚 12.5.6](https://m.wandoujia.com/apps/282701/history_v125600)，签名证书与 12.1.1 相同 | `b125886e875b13c20b7b23dc924e8a3a51518d41192f02357a5a6f0972079a94` |

## 公考雷达：启动结果

| 环境 | 实际观察 |
|---|---|
| Vector 作用域内，无定制 | PID 3884 打印 `Policy loaded=true enabled=[screenshot, vpn, proxy, developer, debug, selinux]`。Flutter 工作线程加载原生库时收到 `SIGILL`，首帧为 `linker64` 的 `do_dlopen+16`。 |
| 保留 Vector 作用域，通过设置页关闭六项 | PID 17235 打印 `Policy loaded=true enabled=[]`。启动到首次协议页，未出现上述 `SIGILL`，但两秒后仍主动退出，Android 记录为 `EXIT_SELF`，状态码 255。 |
| 同一套环境，移出作用域 | 首次使用协议上方出现 `Rooted device detected.Cannot run in this environment.`。PID 4488 主动退出，Android 记为 `EXIT_SELF`，状态码 255。 |
| 原厂 SDK 镜像，未装模块 | 提示 `Emulator detected.Please use a physical device.`。PID 2506 同样以 `EXIT_SELF`、状态码 255 退出。 |
| Google Play 正式镜像，未装模块 | [实拍提示](evidence/startup-20261130/gongkaoleida-emulator-warning.png)仍为 `Emulator detected. Please use a physical device.`。17:35:18 显示启动页，17:35:20 PID 5723 以 `EXIT_SELF`、状态码 255 退出。 |

注入组的原生崩溃和未注入组的主动退出是两种现象。后续用同一模拟器副本复查时，再次在 `do_dlopen+16` 收到 `SIGILL`。崩溃记录中的运行时内存显示：这个位置是另一段跳转数据的一部分；该跳转的目标地址在公考雷达自带的 `libnesec.so` 内。同版本磁盘上的 linker 在同一位置是正常的 `stp` 指令。Vector 2.2 的原生库注册也会在 [`do_dlopen`](https://github.com/JingMatrix/Vector/blob/v2.2/native/src/core/native_api.cpp) 安装回调，两边会使用同一个入口。

项目自己的验证器在六项全开和移出作用域两组，都在后台线程成功加载 `libenvironmentprobe.so`、在主线程加载 `libdetector.so`，8 秒后仍在前台。这个对照通过，说明普通原生库加载没有复现公考雷达的崩溃；不能据此把公考雷达标为通过。临时作用域和定制已恢复。此阶段尚未获得 vivo 代理提示的读取入口；后面的 lwtclash 实测补齐了该证据。

[IntegratedEntry.java](../app/src/main/java/io/github/lwtdzh/appstateshield/IntegratedEntry.java) 负责读策略并按开关安装代理 Hook；作用域内无定制，会启用代理项。[ProxyHooks.java](../app/src/main/java/io/github/lwtdzh/vpnstateshield/ProxyHooks.java) 允许系统联网组件读真实代理配置，所以这项屏蔽不提供直连路由。真机验证保留用户现有网络状态；没有通过关闭代理来把问题标为解决。

## 中国移动：打开过首页，再退出

| 版本与环境 | 实际观察 |
|---|---|
| 12.1.1，作用域外和作用域内 | 两次启动均在约 1 秒后崩溃：`SIGSEGV / SEGV_MAPERR`，地址 `0x1fc`，两帧均无符号。作用域内的日志显示 Vector 加载了模块入口类，但没有六项策略安装完成的日志。 |
| 12.5.6，同一镜像，作用域外和作用域内 | 两次均显示首次协议。确认后都进入 `AppTabFragment`，随后出现 `DECMsgDialog`，主进程分别以 `SIGNALED / 9` 退出。未采集到能说明发送方的证据。 |
| 12.5.6，原厂 SDK 镜像，未装模块 | 确认协议后也进入 `AppTabFragment`。16:39:04 显示 `DECMsgDialog`，16:39:07 主进程 2582 收到 `SIGKILL`。 |
| 12.5.6，Google Play 正式镜像，未装模块 | 17:35:44 显示 `DECMsgDialog`，[实拍标题为 **Emulator Warning**](evidence/startup-20261130/china-mobile-emulator-warning.png)，正文写明应用运行在模拟器中。17:35:47 主进程 5864 收到 `SIGKILL`。 |

12.5.6 到达首页只说明启动进度比 12.1.1 更远，不能当作版本升级已解决退出。如果 vivo 上同一版本只在有作用域时退出，下一步应保留同一网络和应用数据，分别测一次作用域关闭和开启后的冷启动，采集两次主进程的退出记录、异常栈和模块策略日志。手机不需要清除数据来做这个对照。

核查了[公考雷达官方产品与下载页](https://www.gongkaoleida.com/download/index.html)和[中国移动官方客户端下载页](https://www.10086.cn/cmccclient/)，未找到公开说明支持模拟器运行的测试 APK 或客户端测试入口。官方网页版可以用于日常操作，但不能替代两个 Android 客户端在 Vector 作用域内的验收。

## vivo 上的原生检查与补丁

设备为 vivo V2419A、Android 16 / API 36、ARM64，KernelSU 提供 Root。保留应用数据和账号，没有清数据、登录操作或更改系统 SELinux 模式。原模块为 0.4.13，安装字节 SHA-256 为 **5bffe4dbae6becf2c49f5918eb495c6b9123d5c88fadce0d02c49160733493e5**。中国移动为 12.5.6；调查期间只临时改变本模块对该包在用户 0 下的作用域。

运行时证据说明，中国移动作用域内的原始退出由它自己的检查代码发起：内核记录子进程创建及子进程发送 SIGKILL；对应匿名执行区内，ARM64 指令先直接调用 getppid，再用 kill 向父进程发送信号 9。这不是根据 Android 退出原因中的 SIGKILL 猜出的发送方。

断点进一步捕获了检查器的真实输入：它通过直接系统调用读取 **/proc/self/maps**，拒绝无名称的可执行页。首次拒绝的范围与已安装 Vector 原生 ELF 的可执行段一致；添加真实来源名称后，检查又停在 LSPlant 的 Java Hook 跳板页。名称会让注入来源继续可见，没有把它们伪装成系统库。

| 候选 | 真实运行结果 | 当前判断 |
|---|---|---|
| 只登记 Vector 执行段名称 | 公考雷达到达首页；中国移动继续退出 | 中国移动还拒绝另一段内存 |
| 再登记 LSPlant 跳板页名称 | 两款应用在 LSPlant 写入现有页时崩溃 | 原 RWX 页后来被改为 RX；仅添加名称不能解决 |
| 为 LSPlant Hook 分配调用提供临时写权限 | 公考雷达恢复到首页；中国移动仍有原生检查退出 | 修复不能只处理页写入 |
| 提前安装原生读取兼容、恢复后重新登记名称 | 中国移动检查器再次拒绝另一张匿名执行页 | 新断点已确认拒绝位置，仍未通过 |
| V7：按 ELF 指令和 Hook 所有权登记 ART 备份页 | 中国移动打开服务大厅并返回首页；公考雷达加载公告列表 | 这一轮真机页面操作通过，最终回归尚未完成 |

20:39 的断点在中国移动检查器的拒绝分支记录到：**7503f7c000–7503f7d000 r-xp**，没有名称。读取这一张执行页后看到六个 Dobby 风格备份跳板，每个复制原 ART 函数的三条指令，再跳回原函数 +12。V7 按原 ELF 指令、实际返回地址及当前 Hook 所有权确认来源后登记页名称。20:41 的启动进入中国移动首页，20:47 的触屏验证实际打开服务大厅并返回首页，20:49 的公考雷达触屏截图显示“公告”标签和已加载的列表。

中国移动主进程的八秒映射快照，按候选 APK 中每个 ARM64 原生库的 ZIP 数据偏移核对，确认加载了 libshield、libvpnstate、libdeveloperstate、libselinuxstate 和 libnativecompat。机器伪装未配置，libdevicestate 未加载。两款应用在用户 0 与 999 的原方法策略里均未定制。原始截图含用户应用内容，仅保存在仓库外。

公考雷达候选进程的日志包含六项默认屏蔽，以及 System.getProperty 的代理读取屏蔽事件。部分安装后启动记录为 **Policy loaded=false**：Provider 请求抛出 IllegalArgumentException 后使用默认全开。这些记录只能证明默认方法安装，不能证明策略读取成功。后续实拍确认，vivo 将打开模块设置的请求拦在“选择要使用的应用”本体/分身选择页；此前脚本只是退出选择页。实际选择本体后，前台记录为用户 0 的模块 SettingsActivity；shell 对自身包的只读策略请求成功。目标应用的实际策略读取仍需以本次启动日志核对，不能由 shell 的成功请求代替。

完整原始日志、断点缓冲和崩溃转储留在仓库外的私有调查目录，不纳入提交；公开记录只描述函数、指令、状态和恢复核对，不附账号或应用内容。当前源码为 0.4.15 候选，未提交、推送或发布。

## 本轮测试选择与中断记录

本轮修改 IntegratedEntry、NativeLibraries、nativecompat 和共享代码所有权核对，影响提前注入及共享原生 Hook。因此选择真实 Permissive/Enforcing 基线、六项 64 组合、原生截图/普通读取/clone 对照、原生代码视图夹具，以及两款真机应用的页面操作；不重跑未改变的设备字段格式、位置预设或全部手册目录。

正式构建的 ARM64 nativecompat 夹具已通过：原生代码视图保留普通内存、返回长度、错误和其他进程读取；目标将 LSPlant ABI 分配夹具的实际页设为 RX 后，包装器仍可追加，并恢复为 RX。ARM64 入口重定位、阻塞 syscall 返回和已有第三方入口等原对照也通过。结果为 [native-compat-20261130-results.json](native-compat-20261130-results.json)，这是本地可执行夹具，不能作为 vivo ART 的替代证据。

第一轮 64 组合在 25 项通过后，M6-010101 等待测试结果超时。系统日志明确记录 system_server 的 Watchdog 因 BinderThreadMonitor 阻塞 65 秒杀掉系统进程；系统 Binder 栈等待 ISub.getActiveSubIdList。模拟器电话服务同时持续报告无法打开 host channel。独立的 VPN 夹具随系统死亡停止，这次中断不能记为屏蔽通过。

验证器的 ProbeActivity 在运行显式 SELinux/VPN 命令时，还创建并启动了设备面板，附带每两秒电话采样。修正后，显式 selinux、vpn-start、vpn-stop、module-list 命令只运行请求的检查；普通打开及 environment 入口保留原面板。原读取断言未删减。由于启动行为有实际改动，修正验证器后重新建立本轮基线；中断前的 25 项及其原 APK、构建输入保存在 [原报告](legacy/selinux-0.4.15-before-fixture-panel-fix-20261130.json)和[原构建记录](legacy/build-inputs-0.4.15-before-fixture-panel-fix-20261130.json)，不覆盖或改写成最终 APK 的证明。

修正后的 64 组合全部通过。后续 L09 独立 UID 检查首次报告未注入，实际日志却显示策略读取和 SELinux 安装成功；原因是本轮把临时 sample APK 直接用 Android 默认调试签名安装，验证器身份检查按项目原签名拒绝接管状态标记。使用 scripts/sign-apk.py 按原外部身份重新签名，并只替换本轮新增的两个临时 APK 后，独立 UID 检查通过。续跑保留了 64 个已通过组合，未重跑它们。这一阶段的 82 项包括真实模式基线、真实 VPN/代理请求、64 组合、独立策略、默认未来方法、HTTPS 与 Provider 读写隔离、十次冷启动和三组原生文件/错误/六参数/clone 对照；[该阶段完整结果](legacy/selinux-0.4.15-results-before-proxy-selector-fix-20261130.json)保留了先前失败，L99 核对原 APK、模式、作用域、设置、权限、VPN 和测试文件恢复。它们归属于本阶段的 APK。

## 21:08 的候选核对：当时没有代理

此阶段模块 SHA-256 为 **7cae0f85a02f829f98133f630d0df295c02add42bc5ef425e1f8beb0b1441484**，验证器为 **e14d0210492da442bb5e52d3484c954ec277f0279ae910e95ef46e969a345a73**。两个正式 APK 均核对版本、原签名、四 ABI，以及实际 DEX 类定义中不包含 debug 厂商夹具。四 ABI 是编译结果；本轮运行验证为 API36 ARM64。此后代理修复产生了同版本的新候选，最终哈希见后文。

21:08 的中国移动主进程为 25386，实拍服务大厅和返回首页后仍为同一进程。21:09 的公考雷达主进程为 27936，21:11 实际点击“公告”后显示已加载列表，仍为同一进程。两者均在用户 0 的本模块作用域内，无方法定制，机器伪装未启用。两个进程的可执行映射均按最终已安装 APK 的 ZIP 数据偏移确认加载 nativecompat、shield、vpnstate、developerstate、selinuxstate；devicestate 未加载，真实来源名称继续可见。公考雷达本轮日志明确记录 **Policy loaded=true** 和六项默认方法。中国移动本轮流只捕获到提前初始化，没有捕获 Policy loaded 标记；功能库映射另行核对，不能补写策略日志。

最终保留已安装候选，并保留本次目标：中国移动用户 0 加入作用域，公考雷达原作用域保持。用户 0/999 的 policies 和 device_profiles 原始字节相同，其他作用域及模块启用状态相同；未清应用数据、未修改网络、未改真机 SELinux。脱敏记录及私有截图的哈希见 [vivo-startup-0.4.15-20261130.json](vivo-startup-0.4.15-20261130.json)。

截至 21:11，公考雷达的剩余步骤是恢复用户当时使用的实际代理条件，再采集其真实读取、屏蔽后的读数和提示。当时系统全局代理为空，活动网络没有 HTTP 代理或 VPN；该阶段只能证明候选在无代理网络可以加载内容。

## lwtclash 开启后的实际调用与修复

用户随后开启 lwtclash，公考雷达立即显示“检测到代理，请关闭代理”。21:23 的用户 0 冷启动明确记录策略读取成功，六项方法全部开启；页面仍为代理提示。这证明原问题没有因中国移动的原生兼容修复而消失。

临时记录代理接口的类名、方法名和 routing() 判断，不记录代理地址、请求 URL、凭据或内容。21:24 的失败进程 2211 捕获到 **com.midas.base.utils.XUtil.isProxyEnabled → sun.net.spi.DefaultProxySelector.select → java.net.Proxy.type**。直接检查的 routing=false；同一进程的 OkHttp RouteSelector 调用为 routing=true。应用先读取系统属性，再直接询问选择器；旧 Hook 屏蔽了前者，选择器仍返回真实 HTTP 代理。选择器内部读取系统属性时又被识别为系统联网路径，所以只屏蔽 System.getProperty 无法覆盖这次直接检查。脱敏调用链见 [proxy-callers.txt](evidence/startup-20261130/proxy-callers.txt)。

ProxyHooks 现在只在 select 成功返回且调用方被已有 routing() 判断为观察时，将含代理的列表替换为 NO_PROXY。OkHttp 和系统联网仍取得真实结果；原异常保留。当前默认选择器及 DefaultProxySelector/PacProxySelector 均安装 Hook，处理系统随后替换选择器的情况。修改没有指定公考雷达包名或绕过它的检测函数，临时日志已从最终 APK 删除。

| 同一 lwtclash 开启条件 | 真实结果 |
|---|---|
| 修复前，六项全开 | 首页显示“检测到代理，请关闭代理”；捕获到上述选择器调用 |
| 最终候选，21:27 的公考雷达进程 5872 | loaded=true，六项全开，首页加载完整推荐内容 |
| 最终候选，真实点击公告及文章 | 公告列表和“杭实集团2027校园招聘”详情加载，正文图片可见 |
| 最终候选，中国移动进程 7478 | 首页 → 服务大厅 → 返回首页，主进程保持不变 |

最终模块 SHA-256 为 **df8da89a9f42799c2e465fa0994828b7c43d82e90c044ebcea1557e59add6b72**，验证器为 **9ebea5c3bfaa47228cc719159a865fb2a9a82e27403822864e6d526f9a86e5f6**。版本仍为 0.4.15 候选；[安装包记录](startup-0.4.15-artifacts.json)核对原签名、四 ABI 和真实 DEX 类定义。两款应用的功能库按最终已安装 APK 的 ZIP 偏移核对，机器伪装库未加载。实际网络转储中的 VPN 网络带 HTTP 代理，lwtclash 始终保持开启；全局代理键为空不能代表这个网络没有代理。

本次选择新增代理查询及六项相互作用检查，最终 APK 的 **79 项全部通过，其中 64 个开关组合用了 57.364 秒**。proxy 开启时直接选择器只返回 DIRECT，关闭时返回 HTTP；两种情况下真实本地 HTTP 代理请求均返回 204，actualHttpProxyUsed=true，空参数异常仍保留。真实模式基线、独立 UID、默认未来方法、HTTPS 与 Provider 隔离、十次冷启动也通过。最终结果及构建输入关联保存在 [selinux-0.4.15-results.json](selinux-0.4.15-results.json)；三个较早的原生测试按原 APK 哈希保留，不算作最终 APK 的新测试。模拟器原 APK、设置、作用域、权限、模式及夹具已恢复，然后停止。

真机核对证明用户 0/999 的模块 XML 原始字节、其他模块状态和作用域保持，账号与应用数据保留，没有修改代理配置或真机 SELinux。最终取证流没有再次捕获到两款应用的完整策略标记，因此公考雷达的策略证据引用同一最终 APK 在 21:27 的 loaded=true 日志；中国移动只有原生初始化和功能库映射证据，未补写不存在的策略日志。[真机记录](vivo-startup-0.4.15-20261130.json)保存这些区别、APK 哈希、页面截图哈希和设置核对。

两款第三方客户端在模拟器主动拒绝运行，客户端页面验收使用已授权 vivo；六项开关验证使用专用模拟器。运行证据只覆盖 API36 ARM64。代理屏蔽保留实际联网路由，应用自定义选择器及未被 routing() 识别的网络库仍需要独立验证。
