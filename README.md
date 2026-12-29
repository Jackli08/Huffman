# 哈夫曼文件压缩器

基于 C99 实现的哈夫曼文件压缩 / 解压工具，支持静态哈夫曼压缩（含 STORED 原样回退）、FGK 自适应哈夫曼压缩、CRC32 完整性校验、MD5 文件比对，以及多文件 / 目录树归档打包。

## 1. 命令一览

| 命令格式 | 功能 | 说明 |
|---|---|---|
| `huffman.exe -c <源文件> <目标文件>` | 静态哈夫曼压缩 | 压缩后不划算时自动回退为 STORED（原样存储） |
| `huffman.exe -d <压缩文件> <目标文件>` | 解压（统一入口） | 自动识别 flags `0x00` 静态 / `0x01` STORED / `0x02` 自适应 |
| `huffman.exe -d <压缩文件> <目标文件> <md5>` | 解压并比对 MD5 | `<md5>` 为 32 位十六进制（大小写均可）；不一致返回 3，输出文件保留 |
| `huffman.exe -a <源文件> <目标文件>` | 自适应哈夫曼压缩 | FGK 算法，文件头 flags 写 `0x02` |
| `huffman.exe -v <文件1> <文件2>` | 比较两个文件的 MD5 | 一致输出 `MD5 Match!` 并返回 0；不一致返回 3 |
| `huffman.exe -p <包路径> <文件1> <文件2> ...` | 多文件打包 | 包内条目只存文件名（自动去掉目录路径） |
| `huffman.exe -t <包路径> <目录> [前缀]` | 打包整个目录树 | 可选 `[前缀]` 指定包内顶层目录名 |
| `huffman.exe -x <包路径> <输出目录>` | 解包归档到指定目录 | 自动还原目录结构 |
| `huffman.exe -1 <包路径>` | 列出包内文件清单 | **注意 `-1` 是数字 1** |

不带参数或参数格式错误时，程序会打印完整的 `usage:` 用法说明并返回退出码 `1`。

## 2. 快速测试流程

建议在专门的测试子目录中运行：

```bat
:: 1. 准备一个测试文件
echo hello huffman hello world > sample.txt

:: 2. 静态压缩 -> 解压 -> 比对 MD5
huffman.exe -c sample.txt sample.huf
huffman.exe -d sample.huf sample.dec
huffman.exe -v sample.txt sample.dec

:: 3. 解压时传入期望 MD5 自动校验（先用上面 -c 输出的 md5 替换）
huffman.exe -d sample.huf sample.dec2 上一步打印的32位md5

:: 4. 自适应压缩 -> 用同一个 -d 解压 -> 比对
huffman.exe -a sample.txt sample_ad.huf
huffman.exe -d sample_ad.huf sample_ad.dec
huffman.exe -v sample.txt sample_ad.dec

:: 5. 归档打包 / 列表 / 解包
huffman.exe -p test.arc sample.txt sample.huf
huffman.exe -1 test.arc
huffman.exe -x test.arc extracted
huffman.exe -v sample.txt extracted\sample.txt

:: 6. 目录树打包
huffman.exe -t tree.arc extracted mydir
huffman.exe -x tree.arc tree_out
huffman.exe -1 tree.arc
```

在终端检查程序退出码：

| 终端 | 查看上一条命令退出码 |
|---|---|
| cmd | `echo %ERRORLEVEL%` |
| PowerShell | `$LASTEXITCODE` |
| Git Bash | `echo $?` |

## 3. 退出码约定

| 退出码 | 含义 | 典型场景 |
|---|---|---|
| `0` | 成功 | 压缩/解压成功、MD5 比对一致、归档操作成功 |
| `1` | 参数 / 用法错误 | 无参数、少参、多参、未知选项、MD5 字符串不是 32 位十六进制 |
| `2` | IO / 文件错误 | 源文件不存在、无读写权限、压缩或解压模块返回 IO 错误 |
| `3` | 数据 / 校验错误 | 压缩包格式损坏、头部 CRC32 与实际数据不符、MD5 不一致、未知 flags |

防破坏保证：
- 压缩与解压均拒绝 `源文件路径 == 目标文件路径`（返回非 0，源文件不会被截断）。
- 解压时先写入临时文件，CRC32 校验通过后再提交到目标路径；解压失败时**不会留下半截输出文件，也不会覆盖破坏目标位置已有的旧文件**。

## 4. 文件格式与校验说明

压缩文件头固定 **16 字节**（小端）：

| 偏移 | 长度 | 内容 |
|---|---|---|
| 0 | 2 | magic：`'H'`、`'F'` |
| 2 | 1 | version：`0x01` |
| 3 | 1 | flags：`0x00` 静态哈夫曼、`0x01` STORED 原样、`0x02` 自适应 FGK |
| 4 | 8 | 原始文件字节数 `orig_size`（u64 小端） |
| 12 | 4 | 原始数据 CRC32（IEEE，`0xEDB88320`） |

- `0x00` 静态：头后接 2 字节符号种数 `N`（u16 小端）+ `N` 个表项（1 字节符号值，按符号值严格升序 + varint 编码的出现次数），随后是 MSB-first 位流；单符号文件退化为 1 位码 `0`。
- `0x01` STORED：头后直接是原始文件字节。
- `0x02` 自适应：头后直接是自适应位流（新符号先写 NYT 路径码，再写 8 位符号原码），**没有频率表**。
- 压缩文件**末尾没有附加 MD5**。文件级 MD5 校验由 main 的 `-v` 和 `-d ... <md5>` 在程序层完成；压缩包内部的完整性校验依靠头部 CRC32（三种 flags 经 `-d` 解压时都会先写入临时文件并强校验 CRC32，通过后才改名为目标文件）。

## 5. 建议验收测试清单

1. **基本往返**：空文件、1 字节文件、单符号重复文件、文本文件、中文 UTF-8 文件、图片/二进制文件分别 `-c` 和 `-a` 压缩后 `-d` 解压，用 `-v` 验证 `MD5 Match!`。
2. **STORED 自动回退**：压缩不可压缩的随机字节文件（如随机生成的几 KB 数据），静态 `-c` 产物的 flags 应为 `0x01`（第 4 个字节为 `01`），大小约 `16 + 原大小`，解压后字节一致。
3. **压缩率报告**：英文文本、中文文本、源码代码等典型样本的压缩率对比（静态 vs 自适应）。
4. **参数错误**：无参、`-c` 只给一个参数、`-d` 多给乱写的参数、未知选项 `-z`，均应打印 usage 并返回 1。
5. **损坏文件**：用十六进制编辑器改坏 magic、version、flags，或翻转中间若干数据位，`-d` 应返回非 0（CRC 不符返回 `3` 或格式错误 `3`），且不残留损坏输出。
6. **大文件分块流式**：100MB 文件压缩与解压过程峰值内存约 5MB 左右，不随文件大小线性增长。

## 6. 已知边界（测试前请知悉）

- **自适应压缩暂无 STORED 回退**：`-a` 压缩纯随机数据等不可压内容时，体积可能略大于原文件；`-c` 静态压缩始终有 STORED 兜底。
- **文件路径含空格**：在终端中请用英文双引号括起来，例如 `huffman.exe -c "my file.txt" "out file.huf"`。
- **提示文案为英文**：为避免 Windows 默认 GBK 控制台显示 UTF-8 中文乱码，程序内的报错与用法提示统一使用英文。
