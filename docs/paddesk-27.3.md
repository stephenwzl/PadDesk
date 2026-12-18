<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# PadDesk 38 与 macOS 27.3

小米平板 9 Pro Max 上的系统版本为 macOS 27.3（26C62）。从 27.2.1 切到
27.3 需要全新安装。已经装好 27.3 的设备可用同签名的 PadDesk 38 覆盖更新，
保留系统和个人文件。[构建命令](gpu/pad-9-pro-max.md#build-on-macos)

本次同步基于 [iDroid 227a21f](https://github.com/tiann/iDroid/commit/227a21f54a7a8b2fe4aaf8ebf1324c43a9b4f811)，
集成了 [27.3 固件支持](https://github.com/tiann/iDroid/pull/2990)、
[Finder 路径修复](https://github.com/tiann/iDroid/pull/3352) 和
[个人目录属主修复](https://github.com/tiann/iDroid/pull/3320)。

## 天气与定位

长按 Android 桌面上的 PadDesk 图标，打开「设置 → 硬件与权限」，开启
「仅在 macOS 前台共享位置」。新装和从 36 升级时默认关闭，Wi-Fi 的 Android
定位授权和此开关相互独立。精度取决于 Android 系统的授权和可用定位源。
首次使用时，在 macOS 的「天气」定位请求中点「允许」，选择「我的位置」。
以后可在 macOS「系统设置 → 隐私与安全性 → 定位服务」管理各应用的权限。

- PadDesk 将 Android 的位置通过本机连接传给 macOS 的定位程序，使用 Core Location
  的模拟定位接口。切出、失焦或进入画中画时取消订阅，撤回内核里的坐标并停止模拟。
  已经取得位置的应用可以保留历史预报。重新进入时只接受两分钟内的位置。
- 在小米平板上，「我的位置」能显示本地气温、空气质量和逐小时预报。切回小米桌面时
  Android 记录的定位请求从 1 个变为 0 个，返回后恢复为 1 个。关闭开关后回到前台为 0 个。
- 天气在纽约页面从一维纹理数组读取单层，旧版拒绝了 14 个 `R32Float` 视图和
  7 个 `RGBA16Float` 视图。基于 [iDroid #3036](https://github.com/tiann/iDroid/pull/3036)
  的修复保留原图层和通道映射。切换本地、纽约、洛杉矶和芝加哥，滚动到风力地图，
  `gpu-host.log` 连续五次按分钟统计，`decode-refused` 和
  `command-buffers-failed-invalid-resource` 均为零。
- Mali-G2-Ultra-NX MC16 的 7 项 `tests::view::on_device` 测试通过。设备缺少
  Vulkan 验证层，使用 `METAL2VULKAN_TEST_UNVALIDATED=1`，着色器测试输入在主机
  预先汇编。主机运行时测试 344 项通过，2 项忽略，`one_path` 仍因既有的
  驱动标识和环境变量读取而失败，命中项与修复前一致。

## 桌面小组件

PadDesk 31 上，日历、天气、照片三张卡片的内部区域全白。系统已经生成日历
和天气内容，通知中心读取时 `getattrlist` 返回 `EPERM`。PadDesk 36 识别
macOS 系统组件的 `com.apple.chrono.widgetRenderer` 权限，允许它只读同一用户
各扩展中 `com.apple.chrono` 下的时间线和占位文件。其他应用和写入仍需独立授权。

照片还需要三个按需服务。`linkd` 提供默认配置，`siriactionsd` 解析快捷指令，
`photolibraryd` 打开图库。此前快捷指令服务进入沙盒后仍可访问配置缓存，
会主动退出并反复重启。现在沙盒限制对该缓存目录及其内容的访问。
系统准备工具在首次安装和升级时补建缺失的 `~/Pictures`，保留已有目录的权限。

- 36 在小米平板上两次冷启动后均能看到日历、天气和照片的内容。点击可分别打开对应应用，
  返回桌面后仍能显示。升级前后小组件标识及布局相同。Finder 用 `open -R`
  定位文稿和图片目录分别耗时 0.08 和 0.09 秒。
- 本机通过“照片”创建了空图库，卡片显示系统图标及待处理提示，扩展返回
  `noContentEntry`。新装后若缺少图库，在“照片”中创建默认图库即可。
  有照片时的精选内容轮播尚未验证。
- 测试覆盖 [沙盒访问范围](../tests/host/sandboxtest.cpp) 和
  [旧系统的服务恢复](../tools/fwprep/launchd_test.go)。

## Finder 验证

PadDesk 28 登录时提示找不到个人目录，打开 Finder 时在拼接路径处崩溃。
原先 `/Users` 返回 Data 卷的设备号，按父目录编号 2 反查会走到
`/System/Volumes/Data`。修复后，`/` 和 `/Users` 使用同一个文件设备号，
反查得到 `/`。查询物理挂载点时仍返回 Data 卷。个人目录默认属主为
`darwin:staff`（501:20）。

- 同一份 [volpath](../tests/guest/volpath.c) 测试在 28 上复现错误，在 31 和原生 macOS 上通过。
- 两次冷启动后登录，均无个人目录警告。Finder 能打开个人目录，在文稿中新建和重命名文件夹。
- 在访达中新建的文件夹内写入文本文件，经下载目录移回后，在 Finder 双击打开，
  用文本编辑修改并保存。第二次启动后文件内容一致。

## 构建与适配范围

`scripts/build-pad.py` 从当前检出的 `kernel/` 构建。打包阶段应用
`tools/paddesk/cli-kernel.patch` 和管道关闭逻辑，检查 Mac 输入、音频、
DNS、定位和 GPU 组件。目录中的其他旧版内核补丁仅供历史对照。

保留了 XRing O3 图形适配、[命令行工具](paddesk-cli.md) 和
[Xcode、LLDB 适配](paddesk-xcode.md)。全新系统上运行了宿主机编译的 Swift
示例和文件映射、终端、进程退出、管道及内存回收测试。Xcode、LLDB 和
Codex CLI 需要单独安装，旧版的完整应用测试记录适用于 27.2.1。
