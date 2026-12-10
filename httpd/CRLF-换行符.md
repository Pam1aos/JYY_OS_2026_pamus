# CRLF 是什么：从零开始的换行符指南

> 写给第一次听说 CRLF 的人。看完你应该能回答：
> 换行符到底是什么？为什么有 `\n`、`\r`、`\r\n` 三种？为什么 Linux 上的脚本从 Windows 拷过去会报 `No such file or directory`？怎么一眼看出来、怎么修？

---

## 1. 一句话

> **CRLF 就是"回车 + 换行"两个字符（`\r\n`）组成的行结束符。**

- **CR** = Carriage Return = 回车 = `\r` = ASCII 13 = 十六进制 `0D`
- **LF** = Line Feed = 换行 = `\n` = ASCII 10 = 十六进制 `0A`
- **CRLF** = `\r\n` = 先 CR 再 LF = 字节序列 `0D 0A`

不同操作系统对"一行结束"的约定不同：

| 风格 | 字节 | 使用场景 |
|---|---|---|
| **LF** | `0A` | Linux、Unix、现代 macOS |
| **CRLF** | `0D 0A` | Windows、DOS、网络协议（HTTP 等） |
| **CR** | `0D` | 古老的 Mac OS（Classic，已淘汰） |

---

## 2. 为什么会有"回车"和"换行"两个动作？

这不是计算机发明的，是**打字机**时代的遗产。

```text
            ┌──────────────────────────────┐
            │  打字机                       │
            │                              │
            │  字车 ───────────────►       │  ← 打字时字车向左走
            │                              │
            │  滚筒（纸张）                 │
            └──────────────────────────────┘

CR（Carriage Return，回车）：把字车推回最左边（行首）
LF（Line Feed，换行）      ：把滚筒转一格（跳到下一行）
```

早期的电传打字机（Teletype）里，这是**两个独立的机械动作**：

- 只做 CR：回到行首，但还在同一行 → 会覆盖刚才打的字；
- 只做 LF：下移一行，但还停在行尾；
- 两个都做：才是我们现在理解的"另起一行"。

不同的操作系统继承了不同的习惯：

- Unix 的设计者觉得一个 `\n` 就够表达"新的一行"，于是**只存 LF**；
- DOS / Windows 继承了 CP/M 和打字机的传统，**存 CR+LF**；
- 早期 Mac 选择只用 CR（后来也改成了 LF）。

于是同一个文本文件，在三个系统上"看起来一样"，字节却不一样。

---

## 3. 在程序和文件里长什么样

### 3.1 C 语言里

```c
'\n'   // LF，十进制 10
'\r'   // CR，十进制 13

char s[] = "abc\r\n";   // 5 个字节：'a' 'b' 'c' 0x0D 0x0A
```

C 源码里写 `\n`，在 Linux 上编译运行就是写一个 `0A`；在 Windows 的**文本模式**下，标准库会偷偷把 `\n` 转成 `0D 0A`（这叫"文本模式换行转换"）。用 `"rb"` / `"wb"` 以二进制模式打开就不会转换。

### 3.2 在文件里

一个内容为 "hello" 加一个换行的文件：

```text
Linux（LF）：   68 65 6C 6C 6F 0A
Windows（CRLF）：68 65 6C 6C 6F 0D 0A
```

肉眼在普通编辑器里看不出来，因为编辑器会自动隐藏/统一处理。

### 3.3 HTTP 协议是个特例

HTTP/1.x 的报文格式**明确规定**用 CRLF 作为行结束：

```http
GET /cgi-bin/echo?name=world HTTP/1.1\r\n
Host: localhost:8080\r\n
\r\n
```

所以在 httpd 代码里你会看到：

```c
send(client_socket, "HTTP/1.1 200 OK\r\n", 17, 0);
send(client_socket, "Connection: close\r\n", 19, 0);
send(client_socket, "\r\n", 2, 0);
```

这里的 `\r\n` 是**协议要求**，不是"Windows 风格"。如果只发 `\n`，严格的 HTTP 客户端可能解析失败（curl、浏览器通常比较宽容，能接受裸 LF，但规范要求 CRLF）。

> 注意：CGI 脚本用 `echo "HTTP/1.1 200 OK"` 输出的是 LF。所以课程里的 `cgi-bin/echo` 严格说不完全符合 HTTP 规范，但 curl 能接受，实验不追究这一点。

---

## 4. 怎么一眼看出文件的换行风格

### 4.1 `file`

```bash
$ file cgi-bin/echo
cgi-bin/echo: Bourne-Again shell script, ASCII text executable, with CRLF line terminators
```

看到 **`with CRLF line terminators`** 就说明是 CRLF。

### 4.2 `cat -A`（把特殊字符显示出来）

```bash
$ cat -A cgi-bin/echo | head -2
#!/bin/bash^M$
^M$
```

- `^M` = CR（`0D`）
- `$` = 行尾（LF 的位置）

所以 `^M$` 就是 CRLF；只有 `$` 就是 LF。

### 4.3 `od -c`（最直观）

```bash
$ od -c cgi-bin/echo | head -2
0000000   #   !   /   b   i   n   /   b   a   s   h  \r  \n  \r  \n
0000020       G   e   n   e   r   a   t   e       H   T   M   L ...
```

看到 `\r \n` 就是 CRLF。

### 4.4 `xxd` / `hexdump`

```bash
$ xxd cgi-bin/echo | head -1
00000000: 2321 2f62 696e 2f62 6173 680d 0a0d 0a23  #!/bin/bash....#
                                                  ↑ 0d 0a = CR LF
```

### 4.5 vim

```vim
:set ff?        " 显示 fileformat，unix 或 dos
:set list       " 显示行尾，CRLF 会显示成 ^M
```

### 4.6 VS Code

右下角状态栏会显示 `CRLF` 或 `LF`，点一下可以切换。

---

## 5. 跨平台与 git：为什么 Windows 上"看起来是 LF"，拷到 Linux 就变了

git 有一个 `core.autocrlf` 设置：

| 设置 | 行为 |
|---|---|
| `true` | 检出时把 LF 转成 CRLF（Windows 常用），提交时再转回 LF |
| `input` | 检出保持 LF，提交时把 CRLF 转成 LF（Linux/macOS 常用） |
| `false` | 完全不管 |

所以可能出现：

```text
git 里存的 blob：LF
Windows 工作区检出：CRLF（autocrlf=true）
你把工作区文件 scp/复制到 Linux：CRLF 就带过去了
```

这就解释了本次 M7 的现象：**仓库里是 LF，但 VM 上的 `cgi-bin/echo` 是 CRLF**。

可以用 `.gitattributes` 强制某类文件始终用 LF：

```gitattributes
# 仓库根目录 .gitattributes
*.sh        text eol=lf
cgi-bin/*   text eol=lf
```

Windows 上针对这类"给 Linux 用的仓库"，也可以设置：

```bash
git config --global core.autocrlf input
```

---

## 6. 常见的坑

### 6.1 shebang 带 `\r`：本次 M7 的真实案例

脚本第一行是 shebang：

```bash
#!/bin/bash
```

它告诉内核："请用 `/bin/bash` 来执行这个文件"。

如果这一行是 CRLF，内核实际读到的是：

```text
#! /bin/bash \r
```

于是它去找一个名字叫 **`/bin/bash\r`** 的解释器——当然不存在。

```text
现象：
  access("cgi-bin/echo", X_OK)  == 0     ← 文件存在、有执行位
  execve("cgi-bin/echo", ...)   == -1 ENOENT  ← 解释器 /bin/bash\r 不存在
  execl: No such file or directory
  子进程 _exit(1)
  服务器返回 500
```

**关键点：`ENOENT` 不一定是"文件不存在"，也可能是"shebang 指定的解释器不存在"。** 这就是为什么 `access` 明明成功，`execve` 却报 `No such file or directory`。

### 6.2 Shell 脚本每行末尾带 `\r`

```bash
$ ./script.sh
./script.sh: line 2: $'\r': command not found
./script.sh: line 3: cd: $'\r': No such file or directory
```

因为每一行命令都多了一个 CR，bash 把它当成命令的一部分。

### 6.3 C 程序读文件

```c
fgets(line, sizeof(line), fp);
```

在 CRLF 文件上，`line` 末尾是 `"...\r\n"`，不是 `"...\n"`。于是：

```c
if (strcmp(line, "hello\n") == 0)   // 永远不相等！
```

处理办法：读到文件内容后，把行尾的 `\r` 去掉。很多文本处理程序（Python 的 universal newlines、C++ 的 `getline` 不会去 `\r`）各有各的行为，不能想当然。

### 6.4 Makefile

如果 Makefile 是从 Windows 拷来的 CRLF 文件，make 可能报：

```text
Makefile:10: *** missing separator.  Stop.
```

因为 recipe 行末尾的 `\r` 让 make 认不出这是命令。

### 6.5 其他

- **Python**：以文本模式 `open()` 时默认会做 universal newline，`\r\n` 会被当成 `\n`，通常没事；但脚本的 shebang 同样会中招。
- **CSV / 配置文件**：解析时可能多出 `\r`，导致字段比较失败。
- **HTTP 头**：你自己构造响应时必须写 `\r\n`；反过来，解析别人的数据时也要能容忍 `\r\n`。

---

## 7. 怎么修

### 7.1 命令行

```bash
# 方法 1：sed，去掉每行末尾的 \r
sed -i 's/\r$//' cgi-bin/echo

# 方法 2：dos2unix（需要安装）
dos2unix cgi-bin/echo

# 方法 3：tr
tr -d '\r' < cgi-bin/echo > /tmp/echo.tmp
mv /tmp/echo.tmp cgi-bin/echo
chmod +x cgi-bin/echo      # tr 重定向可能丢权限，记得补
```

### 7.2 vim

```vim
:set ff=unix
:wq
```

或者：

```vim
:%s/\r$//
:wq
```

### 7.3 VS Code

右下角点击 `CRLF` → 选择 `LF`，保存。

想默认新建文件就用 LF，可以设置：

```json
"files.eol": "\n"
```

### 7.4 验证

```bash
od -c cgi-bin/echo | head -2       # 应该只剩 \n
file cgi-bin/echo                  # 不再显示 "with CRLF line terminators"
REQUEST_METHOD=GET QUERY_STRING=name=world ./cgi-bin/echo | head -3
```

---

## 8. 最佳实践

1. **脚本、C 源码、Makefile 一律用 LF**，尤其目标平台是 Linux 时。
2. **不要用 scp/复制粘贴同步"工作区文件"**，优先走 git（配合 `.gitattributes` 和 `core.autocrlf input`）。
3. **在 Linux 上创建 shell 脚本**，用 heredoc 或 vim，避免从 Windows 拷。
4. **HTTP 报文显式写 `\r\n`**，不要依赖 `\n` 被宽容处理。
5. **怀疑换行问题时，先跑 `file` 和 `od -c`**，比盯着编辑器看有效得多。
6. **看到 `No such file or directory` 但文件明明存在时，先怀疑 shebang 的 `\r`。**

---

## 9. 自测题

### 题目 1

一个文件内容是 `abc` 加一个换行：

- Linux 风格字节是什么？
- Windows 风格字节是什么？

<details>
<summary>答案</summary>

- LF：`61 62 63 0A`
- CRLF：`61 62 63 0D 0A`

</details>

### 题目 2

```bash
printf '#!/bin/bash\r\n' > t.sh
chmod +x t.sh
./t.sh
```

会发生什么？为什么？

<details>
<summary>答案</summary>

会失败，类似：

```text
bash: ./t.sh: /bin/bash^M: bad interpreter: No such file or directory
```

内核读取 shebang，把 `/bin/bash\r` 当作解释器路径，找不到。

</details>

### 题目 3

下面哪个命令能显示 CRLF 的 `\r`？

- `cat file`
- `cat -A file`
- `od -c file`
- `wc -l file`

<details>
<summary>答案</summary>

`cat -A`（显示 `^M$`）和 `od -c`（显示 `\r \n`）。`cat` 看不出来，`wc -l` 只数行数。

</details>

### 题目 4

为什么 HTTP 一定要用 CRLF，而 Linux 文件用 LF？

<details>
<summary>答案</summary>

HTTP 是网络协议，规范（RFC）明确要求报文行以 CRLF 结束，这是为了跨平台一致性；Linux 文件系统/工具链约定用 LF，减少了行结束符的历史包袱。两者是不同层面的约定。

</details>

---

## 10. 本次 M7 的复盘

时间线：

```text
1. curl 请求 /cgi-bin/echo
      ↓
2. 服务器进入 CGI 分支
      ↓
3. access("cgi-bin/echo", X_OK) 成功   ← 文件确实在、可执行
      ↓
4. fork + execl("cgi-bin/echo")
      ↓
5. 内核解析 shebang：#!/bin/bash\r
      ↓
6. 找不到解释器 /bin/bash\r（ENOENT）
      ↓
7. 子进程 _exit(1)
      ↓
8. 父进程 waitpid 发现退出码非 0
      ↓
9. 返回 500
```

如果只看到 404，那是第 3 步失败（文件不存在/不可执行/cwd 不对）；
如果看到 500 + `execl: No such file or directory`，基本就是 shebang 的 `\r`。

修复：

```bash
cd ~/JYY_OS_2026/os2026/httpd
sed -i 's/\r$//' cgi-bin/echo
```

不需要重启服务器，下一次请求就会重新 exec 这个脚本。

---

## 11. 一页速查表

| 符号 | 名称 | ASCII | 十六进制 | 作用 |
|---|---|---|---|---|
| `\r` | CR（Carriage Return） | 13 | `0D` | 回到行首 |
| `\n` | LF（Line Feed） | 10 | `0A` | 下移一行 |
| `\r\n` | CRLF | 13, 10 | `0D 0A` | 回车 + 换行 |

| 平台/协议 | 行结束 |
|---|---|
| Linux / Unix / 现代 macOS | LF |
| Windows / DOS | CRLF |
| HTTP / SMTP 等网络协议 | CRLF |
| 老 Mac OS | CR |

| 检查命令 | 看什么 |
|---|---|
| `file f` | `with CRLF line terminators` |
| `cat -A f` | 行尾 `^M$` |
| `od -c f` | `\r \n` |
| `xxd f` | `0d 0a` |
| `vim` `:set ff?` | `dos` / `unix` |

| 修复命令 | 说明 |
|---|---|
| `sed -i 's/\r$//' f` | 去掉行尾 CR |
| `dos2unix f` | 专用工具 |
| `tr -d '\r' < f > f2` | 注意保留权限 |
| vim `:set ff=unix` | 重新保存 |
| VS Code 右下角切 LF | 图形界面 |
