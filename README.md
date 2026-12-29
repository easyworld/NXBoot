<h1 align="center">
  <img src="docs/images/nxboot.png" alt="NX Boot" width="360">
</h1>

<p align="center">
  第一代 Nintendo Switch 的中文启动器<br>
  离线选择系统，联网一键更新 SD 卡上的软件。
</p>

<p align="center">
  <a href="https://github.com/easyworld/NXBoot/releases"><strong>下载最新版本</strong></a> ·
  <a href="docs/features.md"><strong>功能图解</strong></a> ·
  <a href="docs/usage.md">使用指南</a> ·
  <a href="https://github.com/easyworld/NXBoot/issues">反馈问题</a>
</p>

[![NX Boot 首页，可选择虚拟系统、真实系统或原版系统，也可一键更新](docs/images/home.png)](docs/features.md)

## 快速开始

需要能运行 RCM payload 的主机和已配置好 Hekate 的 SD 卡。请先备份 SD 卡，保留原有的 Hekate 启动入口。

1. 从 [Releases](https://github.com/easyworld/NXBoot/releases) 下载文件名以 **`-SD.zip`** 结尾的完整安装包。
2. 解压到 SD 卡根目录，合并同名文件夹。无需替换根目录的 `payload.bin`。
3. 在 Hekate 的 **Payloads** 中选择 **NXBoot.bin**。首次进入可点「完成设置」离线使用。

> 从 0.23.0 之前的版本升级时，请同步替换实际使用的 `NXBoot.bin`，才能启用自动启动和后台更新提醒。在线更新只替换 NX Boot 的界面程序。[安装与升级说明](docs/usage.md#安装与升级)

## 项目资料

[功能图解](docs/features.md) · [自建下载源](docs/self-hosting.md) · [兼容性数据库](https://github.com/easyworld/NXBoot-Database) · [构建与测试](docs/build.md) · [真机验证清单](docs/test-0.23.md)

NX Boot 基于 [HWTest-RCM](https://github.com/Creased/HWTest-RCM) 和 [Hekate](https://github.com/CTCaer/hekate) 开发。参见[依赖版本](sources.txt)和[开源许可](licenses/)。
