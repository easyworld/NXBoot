# NX Boot 私有下载源

[安装、配置和验证](../../docs/self-hosting.md) · [客户端使用指南](../../docs/usage.md)

| 文件 | 运行位置 | 用途 |
| --- | --- | --- |
| `client.py` | 个人电脑 | 生成 SD 卡配置和服务器令牌摘要，检查 HTTPS 下载与续传 |
| `sync.py` | 同步服务或个人电脑 | 验证清单和组件，发布本地快照，支持离线导入和导出 |
| `server.py` | 下载服务器 | 从已验证的快照提供只读下载 |
| `nginx-location.conf` | Nginx 站点 | 将 `/nxboot/` 路径转发到本地 Unix 套接字 |
| `nxboot-mirror*.service`、`*.timer` | systemd | 管理服务进程和定期同步 |

同步服务从 [NXBoot-Database](https://github.com/easyworld/NXBoot-Database) 获取签名清单。NX Boot 组件只接受来自 [easyworld/NXBoot](https://github.com/easyworld/NXBoot/releases) 的发行包，版本标签和文件名必须与清单版本一致。

## 离线测试

在安装了 Python 3 和 OpenSSL 3 的 Linux 系统中，从仓库根目录运行以下命令。

```sh
python3 -B -m unittest discover -s deploy/mirror -v
```

测试先用内置发布公钥验证 [compat.db](../../database/compat.db)，再用临时 Ed25519 密钥签署测试数据库和清单，检查签名、下载地址、文件摘要和断点续传。测试私钥仅在内存中使用，测试不会访问线上服务。
