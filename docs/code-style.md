# OrayOS-Tiny Linux 内核编码规范

本项目遵循 Linux 内核编码规范。本文档提供了核心规则的快速参考。如需完整规范，请参阅官方 [Linux 内核编码规范](https://www.kernel.org/doc/html/latest/process/coding-style.html)。

## 1. 缩进
*   **Tab 宽度为 8 个字符**，因此缩进也应为 8 个字符。
*   不要使用空格进行缩进。
*   **Switch 语句**：`case` 标签应与 `switch` 对齐。

```c
switch (suffix) {
case 'G':
case 'g':
	mem <<= 30;
	break;
case 'M':
case 'm':
	mem <<= 20;
	break;
case 'K':
case 'k':
	mem <<= 10;
	/* fall through */
default:
	break;
}
```

## 2. 长行拆分
*   首选限制是 **80 列**。
*   超过 80 列的语句应拆分为合理的片段，除非超过 80 列能显著提高可读性且不隐藏信息。
*   子句应比父句短得多，并明显地放置在右侧。
*   不要拆分用户可见的字符串（如 printk 消息），因为这会破坏 grep 搜索功能。

## 3. 大括号和空格的放置
*   **K&R 风格**：将左大括号放在行尾，右大括号放在行首。
*   **例外**：函数的左大括号放在下一行的开头。

**函数：**
```c
int function(int x)
{
	body of function;
}
```

**控制语句：**
```c
if (x is true) {
	we do y;
}

do {
	body of do-loop;
} while (condition);
```

*   **Else**：`else` 应与右大括号在同一行。
```c
if (x == y) {
	..
} else if (x > y) {
	...
} else {
	....
}
```

*   **单语句块**：对于单行语句，不要使用大括号。
```c
if (condition)
	action();
```

*   **空格**：
    *   在（大多数）关键字后使用空格：`if`, `switch`, `case`, `for`, `do`, `while`。
    *   不要在 `sizeof`, `typeof`, `alignof`, 或 `__attribute__` 后使用空格。
    *   在二元和三元运算符周围使用空格：`= + - < > * / % | & ^ <= >= == != ? :`。
    *   一元运算符后不加空格：`& * + - ~ ! sizeof typeof alignof __attribute__ defined`。
    *   后缀递增 `++` 和递减 `--` 后不加空格。
    *   结构体成员运算符 `.` 和 `->` 周围不加空格。

## 4. 命名
*   **C 是一种斯巴达式的语言**：名称应简短、悦耳且切中要害。
*   **全局变量**：必须具有描述性的名称（以避免命名空间污染）。
*   **局部变量**：简短的名称（如 `i`, `tmp`）对于计数器/临时使用是可以的。
*   **大小写**：使用 `lowercase_with_underscores`（全小写加下划线）。不要使用 `CamelCase`（驼峰式）或 `HungarianNotation`（匈牙利命名法）。

## 5. Typedef
*   **避免使用 typedef**。保持结构体可见有助于人们理解代码布局。
*   例外：不透明对象（内部结构被隐藏），或特定的整数类型（`u8`, `u16`, `u32`）。

## 6. 函数
*   函数应简短悦耳，并且只做一件事。
*   它们应该能够放在一两个屏幕的文本中（ISO/ANSI 屏幕尺寸为 80x24）。
*   If you have a complex function, and you suspect that a less-than-gifted first-year high-school student might not understand what the function is all about, you should adhere to the maximum limits all the more closely.

## 7. 函数的统一退出
*   允许并鼓励使用 Goto 语句进行错误处理，以简化清理工作。
*   标签名称应具有描述性（例如，`out_buffer:`, `out_lock:`）。

```c
int fun(int a)
{
	int result = 0;
	char *buffer;

	buffer = kmalloc(SIZE, GFP_KERNEL);
	if (!buffer)
		return -ENOMEM;

	if (condition) {
		while (loop) {
			...
		}
		result = 1;
		goto out_free_buffer;
	}
	...
out_free_buffer:
	kfree(buffer);
	return result;
}
```

## 8. 注释
*   注释是好的，但也存在过度注释的危险。永远不要在注释中试图解释你的代码是**如何**工作的：最好是把代码写得**显而易见**，解释写得糟糕的代码是在浪费时间。
*   使用 C89 风格的 `/* ... */` 注释。
*   长（多行）注释的首选风格：

```c
/*
 * This is the preferred style for multi-line
 * comments in the Linux kernel source code.
 * Please use it consistently.
 *
 * Description:  A column of asterisks on the left side,
 * with beginning and ending almost-blank lines.
 */
```

## 9. 数据结构
*   在其创建和销毁的单线程环境之外可见的数据结构，应该始终具有引用计数。

## 10. 宏，枚举和 RTL
*   定义常量和枚举标签的宏名称大写。
*   定义多个相关常量时，首选枚举。
*   大写的宏名称是值得赞赏的，但类似函数的宏可以用小写命名。
*   通常，内联函数优于类似函数的宏。
