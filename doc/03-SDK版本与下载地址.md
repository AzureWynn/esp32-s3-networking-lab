# 03 · 正确的 SDK 版本与下载地址

## 1. 当前环境版本矩阵（务必一一对应）

| 组件 | 版本 | 说明 |
| --- | --- | --- |
| PlatformIO 平台 | espressif32 (官方) | 包号 3.20017.241212 |
| Arduino 核心 | **2.0.17** | = 包号里的 20017 |
| ESP-IDF | **release/v4.4（4.4.7）** | 与核心 2.0.17 配套 |
| lib-builder | **release/v4.4** | 编译 SDK 用 |
| 芯片目标 | esp32s3 | 构建参数 `-t esp32s3` |
| Python | **3.11**（3.11.16） | 旧 IDF 不兼容 3.12+ |
| 构建产物结构 | tools/sdk/esp32s3/ | 旧式结构，替换进 pio |

> 备用（分支 B，对应未来 Arduino 3.x）：core 3.1.0 + IDF release/v5.3 + pioarduino 平台，结构为 esp32-arduino-libs/esp32s3/。

## 2. IDF 4.4 工具链下载地址（macOS arm64）

把这些 tarball 放进 `~/.espressif/dist/`，idf_tools.py 会直接使用，无需联网下载：

| 工具 | 下载地址 |
| --- | --- |
| xtensa-esp32-elf-gcc 8.4.0 | https://github.com/espressif/crosstool-NG/releases/download/esp-2021r2-patch5/xtensa-esp32-elf-gcc8_4_0-esp-2021r2-patch5-macos-arm64.tar.gz |
| xtensa-esp32s2-elf-gcc 8.4.0 | https://github.com/espressif/crosstool-NG/releases/download/esp-2021r2-patch5/xtensa-esp32s2-elf-gcc8_4_0-esp-2021r2-patch5-macos-arm64.tar.gz |
| xtensa-esp32s3-elf-gcc 8.4.0 | https://github.com/espressif/crosstool-NG/releases/download/esp-2021r2-patch5/xtensa-esp32s3-elf-gcc8_4_0-esp-2021r2-patch5-macos-arm64.tar.gz |
| riscv32-esp-elf-gcc 8.4.0 | https://github.com/espressif/crosstool-NG/releases/download/esp-2021r2-patch5/riscv32-esp-elf-gcc8_4_0-esp-2021r2-patch5-macos-arm64.tar.gz |
| xtensa-esp-elf-gdb 11.2 | https://github.com/espressif/binutils-gdb/releases/download/esp-gdb-v11.2_20220823/xtensa-esp-elf-gdb-11.2_20220823-aarch64-apple-darwin21.1.tar.gz |
| riscv32-esp-elf-gdb 11.2 | https://github.com/espressif/binutils-gdb/releases/download/esp-gdb-v11.2_20220823/riscv32-esp-elf-gdb-11.2_20220823-aarch64-apple-darwin21.1.tar.gz |
| xtensa-esp32-elf-llvm 12.0.1 | https://github.com/espressif/llvm-project/releases/download/esp-12.0.1-20210914/xtensa-esp32-elf-llvm12_0_1-esp-12.0.1-20210914-macos.tar.xz |
| esp32ulp-elf 2.35 | https://github.com/espressif/binutils-gdb/releases/download/esp32ulp-elf-v2.35_20220830/esp32ulp-elf-2.35_20220830-macos-arm64.tar.gz |
| openocd-esp32 0.12.0 | https://github.com/espressif/openocd-esp32/releases/download/v0.12.0-esp32-20240318/openocd-esp32-macos-arm64-0.12.0-esp32-20240318.tar.gz |
| cmake 3.23.1 + ninja 1.10.2 | 由 idf_tools.py 自动下载（小文件，联网即可） |

> 说明：openocd 的 20240318 版本是 IDF 4.4 要的；5.3 要的是 20241016，两者都在 `~/.espressif/dist/` 里，idf_tools.py 按需取。

## 3. 已下载到 `sdk/` 的文件（本机离线库）

```
arduino-esp32-3.1.0.tar.gz                # 分支 B 的 arduino 核心（备用）
esp-idf-v5.3.zip                          # 分支 B 的 IDF（备用）
cmake-3.30.2-macos-universal.tar.gz       # 备用 cmake
ninja-mac.zip                             # 备用 ninja
xtensa-esp-elf-13.2.0_20250707-...tar.xz  # 备用 xtensa-esp-elf (新)
xtensa-esp32-elf-gcc8_4_0-...-macos-arm64.tar.gz
xtensa-esp32s2-elf-gcc8_4_0-...-macos-arm64.tar.gz
xtensa-esp32s3-elf-gcc8_4_0-...-macos-arm64.tar.gz
riscv32-esp-elf-gcc8_4_0-...-macos-arm64.tar.gz
xtensa-esp32-elf-llvm12_0_1-...-macos.tar.xz
xtensa-esp-elf-gdb-11.2_20220823-...-darwin21.1.tar.gz
riscv32-esp-elf-gdb-11.2_20220823-...-darwin21.1.tar.gz
esp32ulp-elf-2.35_20220830-macos-arm64.tar.gz
```

## 4. 上游仓库地址（构建需要拉取的源码）

| 仓库 | 分支 / 标签 |
| --- | --- |
| https://github.com/espressif/esp32-arduino-lib-builder | release/v4.4 |
| https://github.com/espressif/arduino-esp32 | 2.0.17（release/v4.4 自动选） |
| https://github.com/espressif/esp-idf | release/v4.4 |
| https://github.com/espressif/esp-dl | 固定 commit（NAPT 无关，依赖树锁定） |
| https://github.com/espressif/esp-rainmaker | 固定 commit |
| https://github.com/espressif/esp-phy-lib | codeload tarball（大，勿用 git） |
| https://github.com/espressif/esp-wifi-lib | codeload tarball（大，勿用 git） |

## 5. 常用软件源

| 用途 | 地址 |
| --- | --- |
| PyPI 镜像（必须） | https://mirrors.aliyun.com/pypi/simple/ |
| GitHub 源码 | https://github.com/（直连） |
| GitHub tarball（大仓库） | https://codeload.github.com/<owner>/<repo>/tar.gz/<sha> |
| 官方工具链 | https://github.com/espressif/<repo>/releases |
| ESP-IDF 官方下载 | https://dl.espressif.com/ |
