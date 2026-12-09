# pthread 同步原语原型详解

> 对应文件：`thread-sync.h` 中的 **Mutex** 与 **Conditional Variable** 两段。
> 这两段本身没有实现任何逻辑，它们只是把 POSIX pthread 的类型和函数**改名**，方便在项目里写得更短。

---

## 0. 先看全貌

```c
// Mutex
typedef pthread_mutex_t mutex_t;
#define MUTEX_INIT()     PTHREAD_MUTEX_INITIALIZER
#define mutex_init(mutex) pthread_mutex_init(mutex, NULL)
#define mutex_lock       pthread_mutex_lock
#define mutex_unlock     pthread_mutex_unlock

// Conditional Variable
typedef pthread_cond_t cond_t;
#define COND_INIT()      PTHREAD_COND_INITIALIZER
#define cond_init(cv)    pthread_cond_init(cv, NULL)
#define cond_wait        pthread_cond_wait
#define cond_broadcast   pthread_cond_broadcast
#define cond_signal      pthread_cond_signal
```

可以分成三类：

| 类别 | 这里的定义 | 实际来自 |
|---|---|---|
| 类型别名 | `mutex_t`、`cond_t` | `typedef` |
| 静态初始化器 | `MUTEX_INIT()`、`COND_INIT()` | `PTHREAD_*_INITIALIZER` 宏 |
| 函数别名 / 包装 | 其余全部 | `pthread_*` 函数 |

所以真正需要理解的原型，是下面这些 `pthread_*` 函数。

---

## 1. 原型总表

以下为 POSIX 标准签名（glibc 头文件里会多出 `__restrict`、`__THROW`、`__nonnull` 等修饰，不影响调用方式）。

### 1.1 Mutex

```c
/* 初始化 / 销毁 */
int pthread_mutex_init(pthread_mutex_t *restrict mutex,
                       const pthread_mutexattr_t *restrict attr);
int pthread_mutex_destroy(pthread_mutex_t *mutex);

/* 加锁 / 解锁 */
int pthread_mutex_lock(pthread_mutex_t *mutex);
int pthread_mutex_unlock(pthread_mutex_t *mutex);
```

### 1.2 Conditional Variable

```c
/* 初始化 / 销毁 */
int pthread_cond_init(pthread_cond_t *restrict cond,
                      const pthread_condattr_t *restrict attr);
int pthread_cond_destroy(pthread_cond_t *cond);

/* 等待 / 唤醒 */
int pthread_cond_wait(pthread_cond_t *restrict cond,
                      pthread_mutex_t *restrict mutex);
int pthread_cond_timedwait(pthread_cond_t *restrict cond,
                           pthread_mutex_t *restrict mutex,
                           const struct timespec *restrict abstime);
int pthread_cond_signal(pthread_cond_t *cond);
int pthread_cond_broadcast(pthread_cond_t *cond);
```

### 1.3 返回值的共性

**所有 `pthread_*` 函数都返回 `int`：**

- `0` 表示成功；
- 非 0 表示错误码（如 `EINVAL`、`EPERM`、`ETIMEDOUT`）；
- **它们不设置 `errno`**，不要用 `perror()` 的方式去查。

项目代码里普遍忽略了返回值，这在“参数一定合法”的前提下是可接受的。

---

## 2. Mutex 部分

### 2.1 `typedef pthread_mutex_t mutex_t;`

`pthread_mutex_t` 是一个**不透明类型**（opaque type）。不同平台内部结构不同，例如 glibc 里它可能是：

```c
typedef union {
    struct __pthread_mutex_s __data;
    char __size[__SIZEOF_PTHREAD_MUTEX_T];
    long int __align;
} pthread_mutex_t;
```

因此：

- 不要自己访问它的成员；
- 不要按值拷贝它（`pthread_mutex_t b = a;` 是未定义行为）；
- 函数传参一律传**指针**。

`mutex_t` 只是让后续代码少写几个字母。

### 2.2 `MUTEX_INIT()` —— 静态初始化器

```c
#define MUTEX_INIT() PTHREAD_MUTEX_INITIALIZER
```

`PTHREAD_MUTEX_INITIALIZER` 是一个**花括号初始化器**，只能用在**变量定义处**，用来初始化具有静态存储期的互斥锁：

```c
static mutex_t mut_t = MUTEX_INIT();
// 等价于
static pthread_mutex_t mut_t = PTHREAD_MUTEX_INITIALIZER;
```

它等价于用默认属性调用 `pthread_mutex_init()`，但**不需要**再调用 init，也**不需要**调用 destroy。

注意：

```c
mutex_t m;
m = MUTEX_INIT();     // ✗ 错误：初始化器不能用于赋值
```

### 2.3 `mutex_init(mutex)` —— 动态初始化

```c
#define mutex_init(mutex) pthread_mutex_init(mutex, NULL)
```

展开后：

```c
pthread_mutex_init(&m, NULL);
```

参数含义：

| 参数 | 方向 | 说明 |
|---|---|---|
| `mutex` | 出参 | 指向待初始化的 `pthread_mutex_t`，**传地址** |
| `attr` | 入参 | 互斥锁属性；`NULL` 表示默认属性 |

默认属性通常意味着：

- 类型为 `PTHREAD_MUTEX_DEFAULT`（glibc 下即普通锁 / fast mutex）；
- **不可重入**：同一线程连续 `lock` 两次会死锁（行为未定义，实际通常卡死）；
- 非进程共享（`pshared = PTHREAD_PROCESS_PRIVATE`）。

动态初始化的锁，用完应调用：

```c
pthread_mutex_destroy(&m);
```

（本项目用的是静态初始化器，所以没有这两步。）

### 2.4 `mutex_lock` / `mutex_unlock`

```c
#define mutex_lock   pthread_mutex_lock
#define mutex_unlock pthread_mutex_unlock
```

这是**对象式宏**，调用时直接替换函数名：

```c
mutex_lock(&mut_t);
// 预处理后 →
pthread_mutex_lock(&mut_t);
```

语义：

- `pthread_mutex_lock(&m)`：尝试获取锁；若已被其他线程持有，则**阻塞睡眠**，直到拿到为止；拿到后返回 0。
- `pthread_mutex_unlock(&m)`：释放锁，唤醒等待该锁的线程之一。
- 对普通锁来说，**应由加锁的同一线程解锁**；由非持有者解锁是未定义行为。

---

## 3. Conditional Variable 部分

### 3.1 `typedef pthread_cond_t cond_t;`

同样是**不透明类型**，同样只能通过指针操作，不能拷贝。

条件变量本身**不保存任何“条件”**，它只是一个等待队列。真正的条件（谓词）由用户自己的变量表达，例如本项目里的：

- `total_round`、`pri_round`
- `num_work`
- `exit_flag`

### 3.2 `COND_INIT()` —— 静态初始化器

```c
#define COND_INIT() PTHREAD_COND_INITIALIZER
```

用于静态/全局条件变量：

```c
static cond_t cond_t_begin = COND_INIT();
// 等价于
static pthread_cond_t cond_t_begin = PTHREAD_COND_INITIALIZER;
```

默认属性意味着：

- 进程内私有（`PTHREAD_PROCESS_PRIVATE`）；
- `pthread_cond_timedwait` 使用 `CLOCK_REALTIME`。

### 3.3 `cond_init(cv)` —— 动态初始化

```c
#define cond_init(cv) pthread_cond_init(cv, NULL)
```

```c
pthread_cond_init(&cv, NULL);
```

| 参数 | 方向 | 说明 |
|---|---|---|
| `cond` | 出参 | 指向待初始化的条件变量，**传地址** |
| `attr` | 入参 | 条件变量属性；`NULL` 表示默认属性 |

动态初始化的条件变量，用完应 `pthread_cond_destroy()`。

### 3.4 `cond_wait` —— 最关键的原型

```c
int pthread_cond_wait(pthread_cond_t *restrict cond,
                      pthread_mutex_t *restrict mutex);
```

参数：

| 参数 | 方向 | 说明 |
|---|---|---|
| `cond` | 入参 | 在哪个条件变量上等待 |
| `mutex` | 入参/出参 | 调用前**必须已被当前线程锁住**；等待期间被自动释放；返回前**重新锁住** |

它做的是一个**原子操作**：

```text
1. 释放 mutex
2. 把当前线程挂到 cond 的等待队列
3. 睡眠
   ────────── 被 signal / broadcast 唤醒 ──────────
4. 重新获取 mutex
5. 返回
```

因此：

- **睡觉时不持有锁**，其他线程可以正常 lock/unlock；
- **返回时一定重新持有锁**，所以返回后可以安全地读写被该锁保护的变量；
- 调用前不持锁是**未定义行为**。

这也是为什么标准写法永远是：

```c
mutex_lock(&m);
while (!predicate) {
    cond_wait(&cv, &m);   // 醒来时仍持有 m
}
/* 处理条件成立后的逻辑 */
mutex_unlock(&m);
```

### 3.5 `cond_signal` 与 `cond_broadcast`

```c
int pthread_cond_signal(pthread_cond_t *cond);
int pthread_cond_broadcast(pthread_cond_t *cond);
```

- `pthread_cond_signal`：唤醒**至少一个**等待者；若当前没人等，**什么也不发生**。
- `pthread_cond_broadcast`：唤醒**所有**等待者。
- 两者都**没有记忆**：信号不会排队，没人等就丢失。必须靠“谓词 + 循环检查”来弥补。

在本项目中的选择：

| 场景 | 使用 | 原因 |
|---|---|---|
| main 通知 4 个 worker 开始一轮 | `cond_broadcast(&cond_t_begin)` | 4 个 worker 都要醒 |
| 最后一个 worker 通知 main 计算完成 | `cond_signal(&cond_t_done)` | 只有 main 一个人在等 |

标准允许**不持锁**调用 signal/broadcast，但前提是谓词的修改在锁内完成。本项目选择在锁内广播，最直观也最安全。

### 3.6 `cond_timedwait`（补充）

```c
int pthread_cond_timedwait(pthread_cond_t *restrict cond,
                           pthread_mutex_t *restrict mutex,
                           const struct timespec *restrict abstime);
```

与 `cond_wait` 相同，但最多等到 `abstime`（**绝对时间**，不是相对时长）。超时返回 `ETIMEDOUT`，并且**同样会重新持有 mutex**。本项目没有使用。

---

## 4. 宏展开对照表

| 你写的 | 预处理后 | 说明 |
|---|---|---|
| `mutex_t m;` | `pthread_mutex_t m;` | 类型别名 |
| `mutex_t m = MUTEX_INIT();` | `pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;` | 静态初始化 |
| `mutex_init(&m);` | `pthread_mutex_init(&m, NULL);` | 动态初始化 |
| `mutex_lock(&m);` | `pthread_mutex_lock(&m);` | 加锁 |
| `mutex_unlock(&m);` | `pthread_mutex_unlock(&m);` | 解锁 |
| `cond_t c;` | `pthread_cond_t c;` | 类型别名 |
| `cond_t c = COND_INIT();` | `pthread_cond_t c = PTHREAD_COND_INITIALIZER;` | 静态初始化 |
| `cond_init(&c);` | `pthread_cond_init(&c, NULL);` | 动态初始化 |
| `cond_wait(&c, &m);` | `pthread_cond_wait(&c, &m);` | 等待（原子释放并重获 m） |
| `cond_signal(&c);` | `pthread_cond_signal(&c);` | 唤醒一个 |
| `cond_broadcast(&c);` | `pthread_cond_broadcast(&c);` | 唤醒全部 |

---

## 5. 在本项目 `gpt_parl.c` 中的对应

### 5.1 全局对象

```c
static cond_t cond_t_begin = COND_INIT();
static cond_t cond_t_done  = COND_INIT();
static mutex_t mut_t       = MUTEX_INIT();
```

三者在程序启动前就完成初始化，不需要 `mutex_init` / `cond_init`。

### 5.2 worker 等待任务

```c
mutex_lock(&mut_t);

while (exit_flag == 0 && ta->pri_round == total_round) {
    cond_wait(&cond_t_begin, &mut_t);   // 原子释放 mut_t 并睡眠
}

if (exit_flag) {
    mutex_unlock(&mut_t);
    break;
}
ta->pri_round = total_round;
mutex_unlock(&mut_t);
```

- 检查谓词时持锁；
- `cond_wait` 在锁内调用，因此“检查 → 睡眠”之间不会出现丢失广播的窗口；
- 醒来时自动重新持有 `mut_t`，所以可以继续安全地读写 `pri_round / total_round`。

### 5.3 main 发起一轮

```c
mutex_lock(&mut_t);
total_round++;
num_work = 0;
cond_broadcast(&cond_t_begin);
mutex_unlock(&mut_t);
```

修改轮次和计数与广播都在同一把锁内，worker 要么在睡（会被广播叫醒），要么还没睡（醒来后检查谓词会直接看到新轮次）。

### 5.4 main 等待一轮结束

```c
mutex_lock(&mut_t);
while (num_work < THREAD_NUM) {
    cond_wait(&cond_t_done, &mut_t);
}
mutex_unlock(&mut_t);
```

worker 端对应：

```c
mutex_lock(&mut_t);
num_work++;
if (num_work == THREAD_NUM) {
    cond_signal(&cond_t_done);
}
mutex_unlock(&mut_t);
```

`while` 而不是 `if`：处理虚假唤醒；`num_work` 谓词：处理 signal 早于 wait 的丢信号。

---

## 6. 易错点清单

1. **`cond_wait` 必须持锁调用。** 调用前没有 `mutex_lock` 是未定义行为。
2. **永远用 `while` 检查谓词，不要用 `if`。** 条件变量允许虚假唤醒；即使不是虚假唤醒，条件也可能被其他线程先消费。
3. **signal/broadcast 没有记忆。** 发送时没人等待就丢失，必须靠共享变量表达“条件已成立”。
4. **修改谓词要加锁。** 否则会出现“检查完、还没睡，信号先到”的经典丢唤醒。
5. **默认 mutex 不可重入。** 同一线程嵌套 `lock` 会死锁，需要递归锁得显式设置 `PTHREAD_MUTEX_RECURSIVE` 属性。
6. **`pthread_mutex_t` / `pthread_cond_t` 不能按值拷贝。** 拷贝后是两个不同的锁 / 条件变量。
7. **动态初始化才需要 `destroy`。** 静态初始化器初始化的对象不需要；动态初始化的对象必须在所有使用者退出后再销毁，且不能销毁正在使用的对象。
8. **返回值是错误码，不是 `errno`。** 需要检查时直接判断返回值。
9. **跨进程共享需要属性。** 默认是进程内私有；跨进程要设置 `PTHREAD_PROCESS_SHARED` 并放在共享内存里。
10. **同一把 mutex 可以搭配多个条件变量。** 本项目就是 `cond_t_begin` 和 `cond_t_done` 共用 `mut_t`；正确性没问题，只是唤醒后可能有额外竞争。

---

## 7. 一页速查

```text
pthread_mutex_t / pthread_cond_t     不透明类型，只能指针操作，不能拷贝

静态初始化（全局）：
    pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t  c = PTHREAD_COND_INITIALIZER;

动态初始化：
    pthread_mutex_init(&m, NULL);          // NULL = 默认属性
    pthread_cond_init(&c, NULL);
    pthread_mutex_destroy(&m);
    pthread_cond_destroy(&c);

加解锁：
    pthread_mutex_lock(&m);
    pthread_mutex_unlock(&m);

等待：
    pthread_cond_wait(&c, &m);
        → 原子：释放 m → 睡眠 → 被唤醒 → 重新获取 m

唤醒：
    pthread_cond_signal(&c);      // 至少一个，没人等就无操作
    pthread_cond_broadcast(&c);   // 全部

正确姿势：
    lock(m);
    while (!pred) cond_wait(c, m);
    /* ... */
    unlock(m);
```

---

## 8. 参考资料

- POSIX `pthread_mutex_init(3)`、`pthread_mutex_lock(3)`
- POSIX `pthread_cond_init(3)`、`pthread_cond_wait(3)`、`pthread_cond_signal(3)`
- glibc 头文件 `<pthread.h>`
- 本项目：`thread-sync.h`、`gpt_parl.c`（`block_worker` / `broadcast` / `wait2unlock`）
