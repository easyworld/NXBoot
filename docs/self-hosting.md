# 自建 NX Boot 下载源

适用于阿里云 ECS、其他云主机或局域网 Linux 服务器。模板将已签名的公开更新包同步到本地磁盘，Switch 通过 HTTPS 读取缓存。客户端默认仍用 GitHub，只有配置了自定义源的设备才会访问你的服务器。

[模板文件](../deploy/mirror/) · [客户端设置](usage.md) · [兼容性数据](https://github.com/easyworld/NXBoot-Database)

## 1. 准备环境

以下命令以 Debian 12、systemd、Nginx 和 Bash 为例。先确认服务器已有一个可用的 HTTPS 站点。已有网站只需增加一个 `location`，无须开放新的公网服务端口。

| 项目 | 要求 |
| --- | --- |
| 域名 | 用自己的域名替换 `mirror.example.org`，提供可达的 IPv4 地址。客户端使用默认 HTTPS 端口 443。 |
| TLS | 提供完整的公开受信任证书链，允许 TLS 1.2、HTTP/1.1。NX Boot 使用[内置根证书](../roots.pem)，最终以设备上的下载源测试为准。 |
| 路径 | 模板固定使用 `/nxboot/`。不要使用纯 IP、显式端口、重定向、网页验证或需要 Cookie 的访问规则。 |
| 出站网络 | 服务器需要访问 GitHub API、GitHub Releases 和发布资产。下载受限时可用下文的离线导入。 |
| 账户 | 在服务器使用有 sudo 权限的普通用户。示例假设 Nginx 工作进程所属组为 `www-data`。 |

阿里云 ECS 使用已有网站时，检查安全组和系统防火墙允许目标用户访问 TCP 443。管理端口继续遵循自己的访问策略。下载程序只监听本机 Unix 套接字。

在个人电脑和服务器上分别安装 Git 并获取代码。以下命令均从仓库根目录执行。

```bash
git clone https://github.com/easyworld/NXBoot-Releases.git
cd NXBoot-Releases
```

## 2. 在个人电脑生成私有配置

使用 Python 3.9 或更高版本。运行 `check` 验证时还需要 Python 的 `cryptography` 包或 OpenSSL 3。Windows 可将 `python3` 换为 `py -3`。

```bash
python3 -B deploy/mirror/client.py init mirror.example.org ../nxboot-private
scp ../nxboot-private/download.sha256 admin@mirror.example.org:download.sha256
```

请替换示例中的域名和 SSH 登录名 `admin`。脚本创建新目录，遇到同名目录会停止，避免覆盖正在使用的配置。

| 文件 | 去向 |
| --- | --- |
| `config.ini` | 仅用于个人电脑和 SD 卡。包含随机生成的明文下载令牌。 |
| `download.sha256` | 上传到服务器。服务端通过这个摘要验证令牌。 |

不要把 `config.ini` 上传到服务器、提交到 Git、放入整合包或粘贴到问题报告里。自建镜像无须 GitHub 令牌、发布签名私钥或主机密钥。

## 3. 安装服务

在服务器执行。首次安装时使用专用账户 `nxboot`。如果这个名称已被其他服务占用，请先调整账户名和两个服务单元。

```bash
sudo apt-get update
sudo apt-get install -y nginx ca-certificates python3 python3-cryptography
```

```bash
getent group www-data >/dev/null
if ! id nxboot >/dev/null 2>&1; then
  sudo useradd --system --user-group --home-dir /var/lib/nxboot-mirror \
    --no-create-home --shell /usr/sbin/nologin nxboot
fi
sudo install -d -o root -g root -m 0755 /opt/nxboot-mirror /etc/nginx/snippets
sudo install -d -o nxboot -g nxboot -m 0700 /var/lib/nxboot-mirror
sudo install -o root -g root -m 0644 deploy/mirror/server.py deploy/mirror/sync.py /opt/nxboot-mirror/
sudo install -o root -g root -m 0644 deploy/mirror/nxboot-mirror*.service \
  deploy/mirror/nxboot-mirror-sync.timer /etc/systemd/system/
sudo install -o root -g root -m 0644 deploy/mirror/nginx-location.conf /etc/nginx/snippets/nxboot.conf
sudo install -o nxboot -g nxboot -m 0600 "$HOME/download.sha256" /var/lib/nxboot-mirror/download.sha256
sudo systemd-analyze verify /etc/systemd/system/nxboot-mirror*.service \
  /etc/systemd/system/nxboot-mirror-sync.timer
```

如果 Nginx 使用其他组，修改 `/etc/systemd/system/nxboot-mirror.service` 中的 `Group=www-data`，让 Nginx 能访问套接字。同步服务仍使用 `nxboot` 组。不要给 Nginx 授予整个数据目录的读取权限。

## 4. 首次同步并启动

```bash
sudo systemctl daemon-reload
sudo systemctl start nxboot-mirror-sync.service
sudo cat /var/lib/nxboot-mirror/current/catalog.json
sudo systemctl enable --now nxboot-mirror.service nxboot-mirror-sync.timer
systemctl list-timers nxboot-mirror-sync.timer
```

`nxboot-mirror-sync.service` 是一次性任务，成功后退出属于正常现象。首次同步须成功生成 `current/catalog.json`，再继续配置网站。若同步失败，请查看下文的故障排查或离线导入。

定时器在每小时第 26 和 56 分钟触发，最多随机延迟 45 秒，实际执行时间还受系统调度影响。同步优先从 GitHub API 获取清单，失败后再尝试 GitHub Raw 和 jsDelivr。组件 ZIP 只取自已签名清单指定的 GitHub 发布地址。

同步程序校验清单和兼容性数据库的 Ed25519 签名，并核对每个 ZIP 的长度与 SHA-256。整组文件就绪后才原子切换 `current`。同步失败时仍可访问上一次成功的快照。每个组件最多保留三个版本，供仍在下载旧版的客户端续传。

## 5. 将下载服务接入 Nginx

编辑目标域名已有的 HTTPS `server` 区块，在区块内部增加这一行。

```nginx
include /etc/nginx/snippets/nxboot.conf;
```

同一个站点只能配置一个 `/nxboot/` 入口。先检查语法，通过后再重载。

```bash
sudo nginx -t && sudo systemctl reload nginx
curl -sS -o /dev/null -w '%{http_code}\n' https://mirror.example.org/nxboot/catalog.bin
```

匿名请求应返回 **401**。模板关闭该路径的响应压缩和访问日志，仅转发下载需要的请求头。保留 Nginx 原有的证书续期和其他网站配置。

## 6. 验证下载和断点续传

回到个人电脑执行。此命令直接测试指定服务器，验证失败不会回退到 GitHub。每次检查会完整下载三个组件，请留意流量。

```bash
python3 -B deploy/mirror/client.py check ../nxboot-private/config.ini
```

通过时应看到 `Anonymous 401`、签名清单和数据库的序号，以及三个文件各自的 `SHA-256 and HTTP 206 OK`。脚本使用本机信任库和 TLS 1.2，不会跟随重定向。

将私有 `config.ini` 复制到 `SD:/nxboot/config.ini`。若已有配置，只替换原有的 `[update]` 段，保留网络和时间设置，避免出现重复键。进入 **高级选项 → 网络与时间 → 下载源 → 测试自定义源**。此操作只验证清单，不安装更新。通过后可回到首页执行一键更新。

生成的配置启用 `fallback_github=1`，正常更新允许回退。若只想测试自己的服务器，可暂时设置为 `0`。更换域名时应重新生成令牌，同时更新服务器摘要和设备配置。

## 离线导入

服务器访问 GitHub 不稳定时，可在联网良好的个人电脑上准备完整的一组文件。两端使用相同版本的同步脚本。

```bash
python3 -IB deploy/mirror/sync.py --export-dir ../nxboot-inbox
scp -r ../nxboot-inbox admin@mirror.example.org:nxboot-inbox
```

在服务器执行。使用新建的暂存目录，避免与上一次导入混合。

```bash
(
  set -e
  stage=$(sudo -u nxboot mktemp -d /var/lib/nxboot-mirror/import.XXXXXXXX)
  sudo cp -R "$HOME/nxboot-inbox/." "$stage/"
  sudo chown -R nxboot:nxboot "$stage"
  sudo -u nxboot python3 -IB /opt/nxboot-mirror/sync.py --import-dir "$stage"
  printf '导入完成，暂存目录为 %s\n' "$stage"
)
```

导入时会重新验签、检查组件摘要并拒绝降级。确认成功后可移走上传目录及本次暂存目录。请勿直接替换 `current` 或手改 `catalog.json`。若使用已有的远程目录重新上传，请先换用空目录。

## 运维和故障排查

```bash
sudo systemctl status nxboot-mirror.service --no-pager
sudo journalctl -u nxboot-mirror-sync.service -n 40 --no-pager
sudo journalctl -u nxboot-mirror.service -n 40 --no-pager
sudo systemctl start nxboot-mirror-sync.service
```

| 现象 | 排查方向 |
| --- | --- |
| 带令牌仍返回 401 | 确认设备的令牌与服务器摘要来自同一次生成。更改地址会清空设备上原有的令牌。 |
| 返回 404 或 503 | 核对域名、路径前缀、Nginx 站点和首次同步结果。 |
| 返回 502 | 检查下载服务状态、Nginx 工作进程组及 `/run/nxboot-mirror/origin.sock` 的权限。 |
| 返回 429 | 等待一分钟再试。默认每个进程每 60 秒限制 60 次有效请求和 64 MiB 响应数据。 |
| 电脑通过但主机失败 | 检查主机对时、DNS、IPv4、完整证书链和 TLS 1.2 支持。禁用该路径上的人机验证、重定向及响应压缩。 |
| 同步超时 | 检查磁盘空间和出站连通性。单次同步上限为 28 分钟，可改用离线导入。 |

**令牌轮换**　在个人电脑生成到一个新目录，上传新的 `download.sha256`。重复第 3 步安装摘要的命令并执行 `sudo systemctl restart nxboot-mirror.service`。验证后更换各台设备的配置。服务只接受当前一组令牌。

**流量控制**　进程限速会在重启后重置，无法限制整台云主机的费用。建议在服务商控制台设置用量提醒或带宽上限。令牌持有者可以访问镜像内的所有公开组件。

**停用服务**　先将设备切回 GitHub，再从目标站点移除 `include` 行，运行 `sudo nginx -t && sudo systemctl reload nginx`。最后执行 `sudo systemctl disable --now nxboot-mirror-sync.timer nxboot-mirror.service`。如有正在执行的同步任务，可另行停止 `nxboot-mirror-sync.service`。停用不会删除已同步的文件。

相关参考：[Nginx 反向代理](https://nginx.org/en/docs/http/ngx_http_proxy_module.html) · [systemd 服务目录和权限](https://manpages.debian.org/bookworm/systemd/systemd.exec.5.en.html) · [systemd 定时器](https://manpages.debian.org/bookworm/systemd/systemd.timer.5.en.html)
