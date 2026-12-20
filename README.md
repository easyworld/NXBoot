<h1 align="center">
  <img src="docs/images/nxboot.png" alt="NX Boot" width="420">
</h1>

适用于第一代 Nintendo Switch 的中文启动器。开机时选择要进入的系统，联网后可一次检查并更新 SD 卡上的 Atmosphère、Hekate、NX Boot 界面和兼容性数据库。

[下载测试版](https://github.com/easyworld/NXBoot/releases) · [使用指南](docs/usage.md) · [自建下载源](docs/self-hosting.md) · [构建与测试](docs/build.md) · [兼容性数据库](https://github.com/easyworld/NXBoot-Database)

![NX Boot 首页，提供虚拟系统、真实系统、原版系统和一键更新](docs/images/home.png)

*模拟器截图。系统版本和可启动状态取决于主机及 SD 卡上的实际配置。*

## 快速开始

需要能运行 RCM payload 的主机、可用的 Hekate 配置和一张已备份的 SD 卡。建议保留独立可用的 Hekate 启动入口。

1. 打开 [Releases](https://github.com/easyworld/NXBoot/releases)，下载文件名以 **`-SD.zip`** 结尾的安装包。
2. 将压缩包解压到 SD 卡根目录，合并同名文件夹。保留自己的启动配置、网络设置和虚拟系统。
3. 使用现有的 payload 加载方式运行 `bootloader/payloads/NXBoot.bin`。
4. 在首页轻触目标系统，核对启动确认页中的系统和路径。也可以用音量键切换、电源键确认。

启动标志和中文错误提示内置在 `NXBoot.bin` 中。通过「一键更新」升级 NX Boot 时，只会更新它的界面程序。要启用新版启动画面，请替换 SD 卡、电脑或注入器上实际使用的 payload。遇到启动错误时，可查看[错误码和处理方法](docs/usage.md#启动画面)。

> 项目处于测试阶段。更新会写入 SD 卡，请保持供电。离线启动不需要连接 Wi-Fi。发布包不含主机密钥或无线固件。

## 功能

| 操作 | 说明 |
| --- | --- |
| 选择系统 | 通过 Hekate 进入虚拟系统、真实系统的自制模式或原版系统。支持多个分区型和文件型 emuMMC。 |
| 检查兼容性 | 为每个目标独立估算系统版本。点按不可用的目标可查看原因，其他目标仍可选择。 |
| 一键更新 | 连接一次 Wi-Fi，检查并更新已安装的组件。主机系统固件保持不变。 |
| 单项维护 | 在高级选项中单独更新组件、查看备份、回滚或启动其他 payload。 |
| 下载与校验 | 默认使用 GitHub，支持自建 HTTPS 下载源、自动重试、断点续传、签名清单和 SHA-256 校验。 |

## 文档

- [使用指南](docs/usage.md) 涵盖 SD 卡目录、首次联网、兼容性提示和恢复操作。
- [自建下载源](docs/self-hosting.md) 介绍如何在 Linux 服务器部署私有镜像，以及如何验证下载和续传。
- [构建与测试](docs/build.md) 提供可复现的容器构建命令和本地回归测试。
- [报告问题](https://github.com/easyworld/NXBoot/issues) 时请附上主机型号、软件版本、操作步骤和错误提示。请遮挡序列号、网络标识和令牌，避免上传私人 SD 卡配置。

## 来源与许可

NX Boot 基于 [HWTest-RCM](https://github.com/Creased/HWTest-RCM) 和 [Hekate](https://github.com/CTCaer/hekate) 开发。依赖及参考项目见 [版本清单](sources.txt)。各第三方组件保留其原始版权和许可声明，详见 [licenses](licenses/) 和对应文件头。
