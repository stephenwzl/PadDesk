<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# PadDesk 36 与 macOS 27.3

小米平板 9 Pro Max 上的系统版本为 macOS 27.3（26C62）。从 27.2.1 切到
27.3 需要全新安装。已经装好 27.3 的设备可用同签名的 PadDesk 36 覆盖更新，
保留系统和个人文件。[构建命令](gpu/pad-9-pro-max.md#build-on-macos)

本次同步基于 [iDroid 227a21f](https://github.com/tiann/iDroid/commit/227a21f54a7a8b2fe4aaf8ebf1324c43a9b4f811)，
集成了 [27.3 固件支持](https://github.com/tiann/iDroid/pull/2990)、
[Finder 路径修复](https://github.com/tiann/iDroid/pull/3352) 和
[个人目录属主修复](https://github.com/tiann/iDroid/pull/3320)。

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
  [旧系统的服务恢复](../tools/fwprep/launchd_test.go)。单独打开天气应用时，
  预报可见，GPU 日志仍有纹理视图改变类型的拒绝记录及无效资源错误。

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
DNS 和 GPU 组件。目录中的其他旧版内核补丁仅供历史对照。

保留了 XRing O3 图形适配、[命令行工具](paddesk-cli.md) 和
[Xcode、LLDB 适配](paddesk-xcode.md)。全新系统上运行了宿主机编译的 Swift
示例和文件映射、终端、进程退出、管道及内存回收测试。Xcode、LLDB 和
Codex CLI 需要单独安装，旧版的完整应用测试记录适用于 27.2.1。
