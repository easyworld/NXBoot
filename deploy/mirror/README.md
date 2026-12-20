# NX Boot 私有下载源

[安装、配置和验证](../../docs/self-hosting.md) · [客户端使用指南](../../docs/usage.md)

| 文件 | 运行位置 | 用途 |
| --- | --- | --- |
| `client.py` | 个人电脑 | 生成 SD 卡配置和服务器令牌摘要，检查 HTTPS 下载与续传 |
| `sync.py` | 同步服务或个人电脑 | 验证清单和组件，发布本地快照，支持离线导入和导出 |
| `server.py` | 下载服务器 | 从已验证的快照提供只读下载 |
| `nginx-location.conf` | Nginx 站点 | 将 `/nxboot/` 路径转发到本地 Unix 套接字 |
| `nxboot-mirror*.service`、`*.timer` | systemd | 管理服务进程和定期同步 |

运行离线测试时，在仓库根目录执行 `python3 -B -m unittest discover -s deploy/mirror -v`。测试目录中的 [catalog-v10.bin](fixtures/catalog-v10.bin) 来自 [NXBoot-Database](https://github.com/easyworld/NXBoot-Database/blob/2a0fd2e8179c482ced138ec7b1fec1290e1357e9/catalog.bin)，仅用于检验签名与解析逻辑。服务运行时从自己的数据目录读取清单。
