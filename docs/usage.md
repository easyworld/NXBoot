# 使用指南

[返回首页](../README.md) · [下载测试版](https://github.com/easyworld/NXBoot-Releases/releases) · [自建下载源](self-hosting.md)

## 安装与升级

安装前备份 SD 卡，确认原来的 Hekate 启动方式可用。首次使用或手动升级时，将 Release 中的 `NXBoot-<版本>-SD.zip` 解压合并到卡根目录。不要删除已有的 `bootloader`、`atmosphere` 或 `emuMMC` 目录。

| 文件 | 用途 |
| --- | --- |
| `bootloader/payloads/NXBoot.bin` | 启动入口 |
| `nxboot/gui.bin` | 界面程序 |
| `nxboot/compat.db` | 离线兼容性数据库 |
| `nxboot/config.example.ini` | 可选设置示例 |
| `nxboot/config.ini` | 个人设置，默认无需创建 |
| `nxboot/wlan_fw.bin`、`nxboot/wlan_nvram.txt` | Wi-Fi 使用的一对本地无线文件，需自行准备，安装包不含这些文件 |

上述相对路径均从 SD 卡根目录开始。若新目录中两个无线文件均不存在，程序可在首次使用无线功能时成对复制旧 `hwtest/` 目录中的有效文件。若只找到一个文件，先检查两份文件的来源和完整性。旧文件仍保留在原位。

运行 `bootloader/payloads/NXBoot.bin`。较早版本使用 `WiFiDownloader.bin` 和 `nxwifi/`。切换到新入口时先安装完整 SD 包，确认可启动和恢复后再处理旧文件。在线更新 NX Boot 只更新界面，不替换启动入口。`-GUI.zip` 由在线更新程序使用，内部路径用于兼容旧客户端，请勿手动将它解压到卡根目录。

## 选择系统

| 首页入口 | 目标 |
| --- | --- |
| 虚拟系统 | SD 卡上的 emuMMC。存在多个系统时可按名称、路径和版本选择。 |
| 真实系统 | 在主机内置存储的 sysMMC 上使用自制模式。 |
| 原版系统 | 通过 Hekate 的原版启动项进入 sysMMC。 |

启动前核对确认页。真实系统和原版系统共享同一份主机版本信息。分区型和文件型虚拟系统各自读取，选择后会再次核对目标。使用 **高级选项 → 虚拟系统详情** 查看各个目标的支持状态。

当前版本根据 BOOT0 构建日期估算 HOS。即使只有一个可能版本，也会标记为估算。只有兼容规则覆盖整个估算范围时，目标才会通过版本检查。无法识别的目标保留为未知。启动还要求 SD 卡上存在匹配的 Hekate 文件和启动项。

若出现黄色提示，点按目标查看原因。检查 `bootloader/hekate_ipl.ini`、`atmosphere/package3`、虚拟系统路径和兼容性数据。可以直接从高级选项打开 Hekate，或从 **其他启动工具** 选择 `bootloader/payloads/` 中的其他 payload。

## 联网与更新

首页离线可用。选择 **一键更新** 后，连接 WPA2 网络，程序会对时、验证签名清单并检查已安装的组件。只有可用的更新才会下载。下载会自动重试，满足续传条件时继续未完成的部分。请在写入和恢复期间保持供电。

- **记住并连接** 会在认证和 DHCP 地址确认后保存一个网络。后续下载失败也会保留网络记录。下次进入联网功能时默认尝试连接。
- **仅本次** 不替换旧网络。切换主机或记录损坏时，可从 **高级选项 → 网络与时间 → 忘记网络** 删除旧记录。
- **网络与时间** 可以控制自动连接、下载源和时区。多源对时及清单验证成功后会记录 UTC 参考时间。若启用 Hekate 同步且能确定时区，可更新现有 `bootloader/nyx.ini` 的时间偏移，并保留夏令时设置。
- **单项更新** 可以单独管理组件。若已有备份，可进入对应组件的回滚页面。回滚会替换当前文件，请在完成后重启。

保留独立启动入口。如果界面无法载入，可在启动时按住音量加尝试救援界面，按住音量减可跳过界面。若恢复提示 SD 卡文件已变化，请先备份现状再检查，避免反复覆盖。

## 可选配置

将 [config.example.ini](../config.example.ini) 复制为 `nxboot/config.ini`。每个键只填写一次。无效配置会阻止联网操作，离线启动仍可使用。

| 配置项 | 值 |
| --- | --- |
| `[update] source` | 默认 `github`。自建源使用 `custom`。 |
| `custom_url`、`token` | 自定义 HTTPS 根路径及下载令牌。参见[部署指南](self-hosting.md)。 |
| `fallback_github` | `1` 允许正常下载回退到 GitHub，`0` 只使用自定义源。测试自定义源时始终禁用回退。 |
| `connect_timeout`、`retry_count` | 连接超时 3 至 30 秒，重试 0 至 4 次。 |
| `[network] auto_connect` | `1` 自动连接，`0` 手动连接。 |
| `[time] ntp_enabled`、`sync_hekate` | `1` 启用，`0` 禁用。 |
| `timezone` | `auto` 或标准时区偏移，如 `+08:00`。 |

省略网络和时间设置时沿用已保存的偏好。网络记录包含可复用的凭据。请勿公开 `wifi.dat`、`config.ini`、临时副本或整张 SD 卡备份。分享存储卡前请忘记网络并移除私人配置。
