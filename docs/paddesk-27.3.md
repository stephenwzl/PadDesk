<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# PadDesk 31 与 macOS 27.3

小米平板 9 Pro Max 上的系统版本为 macOS 27.3（26C62）。从 27.2.1 切到
27.3 需要全新安装。已经装好 27.3 的设备可用同签名的 PadDesk 31 覆盖更新，
保留系统和个人文件。[构建命令](gpu/pad-9-pro-max.md#build-on-macos)

本次同步基于 [iDroid 227a21f](https://github.com/tiann/iDroid/commit/227a21f54a7a8b2fe4aaf8ebf1324c43a9b4f811)，
集成了 [27.3 固件支持](https://github.com/tiann/iDroid/pull/2990)、
[Finder 路径修复](https://github.com/tiann/iDroid/pull/3352) 和
[个人目录属主修复](https://github.com/tiann/iDroid/pull/3320)。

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
