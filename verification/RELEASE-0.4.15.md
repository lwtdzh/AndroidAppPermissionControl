# AppStateShield 0.4.15

修复中国移动加入 Vector 作用域后退出，以及公考雷达在代理屏蔽开启时仍提示“检测到代理，请关闭代理”的问题。

- 中国移动：在应用初始化前，为确认来源的 Vector、LSPlant 和 ART 备份执行页登记真实名称。LSPlant 追加 Hook 时临时恢复已被应用改为 RX 的跳板页写权限，调用返回后恢复原权限。
- 公考雷达：补充 ProxySelector 的直接查询屏蔽。应用直接检查时得到无代理结果，系统和 OkHttp 的实际请求继续使用真实代理路由，原查询异常保留。
- 验证器：增加直接选择器查询和空参数异常检查；显式 SELinux/VPN/module-list 测试命令不再附带设备面板的电话轮询。

正式发布直接使用已经验收的 0.4.15 APK，没有再次修改二进制。两个 APK 均沿用原包名和签名，包含 ARM64、ARMv7、x86 和 x86_64。

授权 vivo V2419A / Android 16 / ARM64 实测：中国移动完成“首页 → 服务大厅 → 首页”；公考雷达在 lwtclash 保持开启时加载首页、公告列表和公告详情。账号、应用数据、两个用户的模块设置和其他作用域保留。实际运行证据为这些页面操作，完整记录见 verification/GONGKAOLEIDA-CMCC-STARTUP-20261130.md 和 vivo-startup-0.4.15-20261130.json。

最终 APK 在专用模拟器上完成 79 项检查，其中包含六项 64 个开关组合、真实 VPN/HTTP 代理请求、原异常、独立 UID、Provider 隔离和十次冷启动。代理屏蔽开启时直接选择器返回 DIRECT，关闭时返回 HTTP；两种情况下真实代理请求均返回 204。原模拟器 APK、设置、作用域、权限、SELinux 模式和夹具已恢复，模拟器已停止。较早 APK 的原生读取及 clone 测试按原哈希保留，不计入最终 79 项。

两款第三方客户端主动拒绝在模拟器运行，因此客户端可用性在上述授权 vivo 验收，64 组合在专用模拟器验证。四 ABI 编译成功，运行证据仅覆盖 API36 ARM64；其他 ROM、长期运行及应用自定义选择器需要另行验证。真实框架注入来源仍可见。

发布附件：

- AppStateShield-0.4.15.apk：主模块，覆盖安装后在 Vector 中启用并设置目标作用域，目标下次冷启动生效。
- AppStateVerifier-0.4.15.apk：保留原身份的验证器，用于查看应用实际读取结果。
- AppStateShield-0.4.15-release.zip：两个 APK、人工手册、详细报告、测试结果和相关源码。
- AppStateShield-0.4.15-SHA256SUMS.txt：上述附件的 SHA-256 校验值。

主模块 SHA-256：df8da89a9f42799c2e465fa0994828b7c43d82e90c044ebcea1557e59add6b72

验证器 SHA-256：9ebea5c3bfaa47228cc719159a865fb2a9a82e27403822864e6d526f9a86e5f6
