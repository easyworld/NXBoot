# 构建与测试

[返回首页](../README.md) · [使用指南](usage.md) · [自建下载源](self-hosting.md)

## 从源码构建 SD 目录

准备 Git、Bash 和能运行 Linux amd64 容器的 Docker。Windows 可使用 Git Bash 和 Docker Desktop 的 Linux 容器模式。依赖源码已随仓库提供，无需初始化子模块。

```bash
git clone https://github.com/easyworld/NXBoot.git
cd NXBoot
bash tools/build.sh
```

[构建脚本](../tools/build.sh) 按摘要拉取工具链镜像，挂载只读源码并在禁用网络的临时容器中运行 [rebuild.sh](../rebuild.sh)。首次拉取镜像需要网络。输出目录如下。

```text
dist/
├── bootloader/payloads/NXBoot.bin
└── nxboot/
    ├── gui.bin
    ├── compat.db
    └── config.example.ini
```

脚本只覆盖以上四个输出文件。请使用独立的构建目录，避免将 SD 卡上的私人设置混入分发包。若只需要使用启动器，直接下载 [SD 安装包](https://github.com/easyworld/NXBoot/releases)。

## 打包与验证

在构建完成后执行 `python3 -B tools/package.py`，在 `dist/` 下生成 SD 与 GUI 两个 ZIP。打包前会核对启动器显示版本、内部版本号，以及客户端和自建镜像的发布地址。以下 SHA-256 校验值适用于 v0.23.2 测试构建。

| 文件 | SHA-256 |
| --- | --- |
| `bootloader/payloads/NXBoot.bin` | `b6291933094b6d9ff2e02e05807670fa602293d01c5ddbc927a7ceda53844cf5` |
| `nxboot/gui.bin` | `622dd6b0b65cb3cbb99bf513db4ed71bf5845e9cf50d69f4f84764f520165fbf` |
| `NXBoot-0.23.2-SD.zip` | `f38a43fb443c5922e92f6e2a0d2dc82ce1e11e753795a36af7b214a3970df0f4` |
| `NXBoot-0.23.2-GUI.zip` | `5a0deeab35f4b85c0c2d76e7fbc0f2a5b564a098ab37be4026a57df968a7e3a6` |

主分支打包脚本统一使用 FAT 标记。直接运行 v0.16.0 标签中的打包脚本时，ZIP 的创建系统字段取决于运行平台，跨平台比对时请校验解压后的文件。

如需还原特定测试版，请在相应 Release 的附件中选择 `NXBoot-<版本>-source.tar.gz`。v0.10.0 至 v0.15.0 的原始标签只包含当时的发布说明及许可证，GitHub 自动打包的标签源码不含完整构建文件。

## 启动资源

常规构建使用仓库中的 `hw/boot_logo.h`。若更换[启动标志](images/nxboot.png)，请使用黑底、白色和薄荷绿的图案，在 Windows PowerShell 中执行 `./tools/pack-logo.ps1`，然后重新构建。脚本按 3×3 像素采样并编码成适用于 RCM 的游程数据。启动时无需从 SD 卡读取图片。

错误提示由 `hw/tools/boot_text.py` 在构建时从 `hw/gui/zh11.c` 提取所需字形。修改后请检查链接和解压空间限制，并用正常卡、空卡和无卡环境测试。

## 本地测试

在 Linux 上安装 Python 3、GCC 和 UBSan。镜像测试还需要 Python 的 `cryptography` 包或 OpenSSL 3。下列测试使用模拟存储、网络事件和公开签名样本，不需要连接主机或访问外网。

```bash
python3 -B tests/hostest15.py
python3 -B tests/reconnect15test.py
python3 -B tests/join16test.py
python3 -B tests/ntp16test.py
python3 -B tests/timing16test.py
python3 -B tests/launch23test.py
python3 -B tests/press23test.py
python3 -B tests/wizard23test.py
python3 -B tests/networks23test.py
python3 -B tests/maintenance23test.py
python3 -B tests/batch23test.py
gcc -O2 -DNET_HOST -fsanitize=undefined -fno-sanitize-recover=all \
  hw/host_tools/test_net.c hw/cpu_wifi/net.c -o /tmp/nxboot-test-net
/tmp/nxboot-test-net
python3 -B -m unittest discover -s deploy/mirror -v
```

[持续集成](../.github/workflows/check.yml) 对主分支和拉取请求执行编译与测试。工作流不发布 Release，也不需要发布签名密钥。实际的无线连接、硬件兼容性和引导结果仍需真机验证。

## 代码导览

| 路径 | 内容 |
| --- | --- |
| [hw/gui/launcher.c](../hw/gui/launcher.c) | 主页、版本检测、启动目标与交接 |
| [hw/gui/gui_wifi.c](../hw/gui/gui_wifi.c) | 连接界面、下载状态和网络偏好 |
| [start23.h](../hw/gui/start23.h)、[pages23.h](../hw/gui/pages23.h)、[notice23.h](../hw/gui/notice23.h) | 启动偏好、向导、倒计时与空闲检查 |
| [networks23.h](../hw/gui/networks23.h)、[networks23_ui.h](../hw/gui/networks23_ui.h) | 多网络与优先级 |
| [repair23.h](../hw/gui/repair23.h)、[maintenance23.h](../hw/gui/maintenance23.h) | 启动项修复及存储维护 |
| [batch23.h](../hw/gui/batch23.h)、[batch23_ops.h](../hw/gui/batch23_ops.h) | 多组件更新、故障恢复与撤销 |
| [hw/cpu_wifi](../hw/cpu_wifi/) | 无线通信和网络状态机 |
| [download.c](../download.c) | 对时、HTTPS、签名清单、断点续传和组件校验 |
| [database](../database/) | 离线兼容性规则、数据库和发布公钥 |
| [deploy/mirror](../deploy/mirror/) | 可选的私有更新镜像及其测试 |
| [sources.txt](../sources.txt) | 上游依赖及参考项目的版本记录 |

`hw/README.md` 是上游硬件诊断项目的说明。NX Boot 的默认编译入口为仓库根目录的脚本。构建参数中的 `GUI_VERSION` 属于上游界面，与启动器显示的版本号独立。

## 更新中文字符

常规编译直接使用已生成的 `hw/gui/zh11.c`。新增中文文案时，使用 Pillow 和 Noto Sans CJK SC Medium 重新生成字形。字形工具从指定的界面源文件中收集字符，新加源文件时需一并更新扫描列表。

```bash
cd hw/gui
python3 ../../tools/build_zh_font.py /path/to/NotoSansCJKsc-Medium.otf
```

字体使用说明见 [Noto 字体许可](../licenses/Noto-OFL.txt)。生成字形后应重新构建并在界面上检查换行与缺字。
