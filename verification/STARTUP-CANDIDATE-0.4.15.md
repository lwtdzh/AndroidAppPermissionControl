# 0.4.15 启动修复测试包

两项问题已在授权 vivo V2419A / Android 16 / ARM64 上通过本轮验收，已安装本包模块。中国移动完成首页、服务大厅和返回首页；公考雷达在 lwtclash 保持开启时完成首页、公告列表和公告详情，原“检测到代理”提示消失。这是测试候选，尚未发布。

包内 AppStateShield-0.4.15.apk 为整合模块，AppStateVerifier-0.4.15.apk 为原包名验证器；两者沿用项目原签名。debug sample APK 不交付。版本、四 ABI、签名及正式类定义检查记录在 startup-0.4.15-artifacts.json。

最终 APK 的 79 项模拟器检查通过，包括六项 64 组合、直接 ProxySelector 查询、原空参数异常、真实 VPN/HTTP 代理请求、真实 SELinux 模式基线、独立 UID、Provider 隔离及十次冷启动。真实代理请求仍返回 204。模拟器原设置、APK、作用域、权限、服务和夹具已恢复并停止。完整结果在 verification/selinux-0.4.15-results.json；较早候选的原生读取、clone 及代码视图夹具结果按原哈希单独保留，不计入最终 79 项。

真机保留中国移动和公考雷达的用户 0 作用域，模块两个用户的原设置字节及其他模块状态、作用域未改变；未清应用数据或修改网络。原始账号页面、日志和转储保存在仓库外。包内只有脱敏说明及截图哈希。

人工步骤见 docs/TEST-MANUAL.md 的 0.4.15 小节；实际调用证据、修复前后结果及限制见 verification/GONGKAOLEIDA-CMCC-STARTUP-20261130.md。同版本候选存在多个 APK，安装时按 startup-0.4.15-artifacts.json 的最终 SHA-256 核对。
