# 02 · SDK 构建与替换流程

## 1. 整体流程

```
① 克隆 esp32-arduino-lib-builder（浅克隆，加快速度）
② update-components.sh 拉取 components（arduino 核心 + IDF + 依赖组件）
③ install-esp-idf.sh 安装 IDF 工具链 + Python 环境
④ export.sh 环境
⑤ idf.py build 编译整个 SDK（输出到 out/tools/esp32-arduino-libs/esp32s3/）
⑥ 把编译产物替换进 PlatformIO 的 framework-arduinoespressif32 目录
```

## 2. 关键前置条件

1. **网络**：必须 `unset http_proxy https_proxy HTTP_PROXY HTTPS_PROXY ALL_PROXY`，直连 GitHub / dl.espressif.com 正常。
2. **Python**：必须用 Python 3.11（本次用 `/tmp/py311` 软链指向 `/opt/homebrew/opt/python@3.11/bin/python3.11`，即 3.11.16）。
3. **PyPI 访问**：`pypi.org` 在本次网络下被墙/超时，必须改用阿里云镜像：
   - `export PIP_INDEX_URL=https://mirrors.aliyun.com/pypi/simple/`
4. **工具链离线安装**：把官方工具链 tarball 放到 `~/.espressif/dist/`，`idf_tools.py install` 会自动从 dist 里取，不联网。

## 3. 本次采用的构建方式（IDF 4.4 / Arduino 2.0.17）

1. 浅克隆 lib-builder：
   ```bash
   git clone --depth 1 -b release/v4.4 https://github.com/espressif/esp32-arduino-lib-builder.git
   ```
2. 修改 `tools/install-esp-idf.sh`：把里面的 `git submodule update --init --recursive` 改为跳过（因 esp_wifi/lib、esp_phy/lib 两个子模块用 git 拉取会断流，改为手动下载）。
3. 手动放好两个大子模块（用 codeload tarball，比 git 协议稳定）：
   - esp_phy/lib  → `https://codeload.github.com/espressif/esp-phy-lib/tar.gz/<sha>`
   - esp_wifi/lib → `https://codeload.github.com/espressif/esp-wifi-lib/tar.gz/<sha>`
4. 运行构建：
   ```bash
   export PATH=/tmp/py311:/opt/homebrew/bin:$PATH
   unset http_proxy https_proxy HTTP_PROXY HTTPS_PROXY ALL_PROXY
   export IDF_TOOLS_PATH=$HOME/.espressif
   export PIP_INDEX_URL=https://mirrors.aliyun.com/pypi/simple/
   ./build.sh -t esp32s3 -A 2.0.17 -I release/v4.4
   ```

## 4. 替换 SDK 到 PlatformIO

1. 找到 pio 内置 SDK 目录：
   ```bash
   ls ~/.platformio/packages/ | grep framework-arduinoespressif32
   ```
   （2.0.17 对应 `framework-arduinoespressif32@src-...`）
2. 找到本次编译产物：
   ```bash
   ls <lib-builder>/out/tools/esp32-arduino-libs/esp32s3/
   ```
   输出应包含 `lib/ include/ ld/ qio_opi/ qio_qspi/ flags/ bin/ pioarduino-build.py` 等。
3. 备份原 SDK 目录，再把产物整体覆盖过去（`lib/`、`include/`、`ld/`、`qio_opi/`、`qio_qspi/` 等）。
4. NAPT 相关改动落在 `libesp_netif.a`（4.4 里 NAPT 由 esp_netif 提供）；替换后重新编译 Arduino 工程即可。
5. 若 pio 检测不到变更，删除 `.pio/` 缓存后重新 build。

## 5. 两条构建分支（对比）

| | 分支 A（本次主力） | 分支 B（已废弃，参考） |
| --- | --- | --- |
| Arduino 核心 | 2.0.17 | 3.1.0 |
| ESP-IDF | release/v4.4（4.4.7） | release/v5.3 |
| lib-builder | release/v4.4 | release/v5.3 |
| PlatformIO 平台 | espressif32（官方，pio 已内置 2.0.17） | pioarduino（fork 平台，官方 espressif32 不支持 core 3.x） |
| 输出结构 | 旧式（tools/sdk/esp32s3/） | 新式（esp32-arduino-libs/esp32s3/ + pioarduino-build.py） |

> 注意：两条分支的 SDK 结构不同，不能混用。当前 pio 用的是 2.0.17，所以只能换分支 A 的产物。分支 B 的产物只适用于 pioarduino 平台。

## 6. 编译产物与缓存位置（本次会话）

1. 5.3 分支已完成：`/var/folders/.../T/opencode/lib-builder-v53/out/tools/esp32-arduino-libs/esp32s3/`（含 NAPT 的 libesp_netif.a / libwpa_supplicant.a）。
2. 4.4 分支进行中：`/var/folders/.../T/opencode/lib-builder-44/out/`。
3. 工具链 dist：`~/.espressif/dist/`（已含 4.4 与 5.3 两套工具的 tarball）。
4. 工具链解压目录：`~/.espressif/tools/`。

> 警告：上述 `lib-builder-*` 目录在 macOS 临时目录（`/var/folders/.../T/`）下，**重启可能被系统清理**。如需保留产物，请拷贝到项目 `sdk/` 或 `idf/` 下。
