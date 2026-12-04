/*
 *  linux/kernel/traps.c
 *
 *  (C) 1991  Linus Torvalds
 */

/*
 * 'Traps.c' handles hardware traps and faults after we have saved some
 * state in 'asm.s'. Currently mostly a debugging-aid, will be extended
 * to mainly kill the offending process (probably by giving it a signal,
 * but possibly by killing it outright if necessary).
 */
#include <string.h> 

#include <linux/head.h>
#include <linux/sched.h>
#include <linux/kernel.h>
#include <asm/system.h>
#include <asm/segment.h>
#include <asm/io.h>

// 以下语句定义了三个嵌入式汇编宏语句函数。有关嵌入式汇编的基本语法见本程序
// 列表后的说明。用圆括号扩祝的组合语句(花括号中的语句)可以作为表达式使用，
// 其中最后的__res是其输出值。
#define get_seg_byte(seg,addr) ({ \
register char __res; \
__asm__("push %%fs;mov %%ax,%%fs;movb %%fs:%2,%%al;pop %%fs" \
	:"=a" (__res):"0" (seg),"m" (*(addr))); \
__res;})

// 取段seg 中地址addr处的一个长字(4 byte).
// 参数：seg - 段选择符；addr - 段内指定地址。
// 输出：%0 - eax(__res)；输入：%1 - eax(seg); %2 - 内存地址(*(addr)).
#define get_seg_long(seg,addr) ({ \
register unsigned long __res; \
__asm__("push %%fs;mov %%ax,%%fs;movl %%fs:%2,%%eax;pop %%fs" \
	:"=a" (__res):"0" (seg),"m" (*(addr))); \
__res;})

// 取fs段寄存器的值(选择符)
// 输出：%0 - eax(__res).
#define _fs() ({ \
register unsigned short __res; \
__asm__("mov %%fs,%%ax":"=a" (__res):); \
__res;})

int do_exit(long code);             // 程序退出处理

void page_exception(void);          // 页异常

// 以下定义了一些中断处理程序原型，用于在函数trap_init()中设置相应中断门描述符。
// 这些代码在asm.s或system_call.s中。
void divide_error(void);
void debug(void);
void nmi(void);
void int3(void);
void overflow(void);
void bounds(void);
void invalid_op(void);
void device_not_available(void);
void double_fault(void);
void coprocessor_segment_overrun(void);
void invalid_TSS(void);
void segment_not_present(void);
void stack_segment(void);
void general_protection(void);
void page_fault(void);
void coprocessor_error(void);
void reserved(void);
void parallel_interrupt(void);
void irq13(void);

// 该子程序用来打印出错中断的名称、出错号、调用程序的EIP、EFLAGS、ESP、fs段寄存器值、
// 段的基址、段的长度、进程号PID、任务号、10字节指令码。如果堆栈在用户数据段，则还
// 打印16字节的堆栈内容。
static void die(char * str,long esp_ptr,long nr)
{
	long * esp = (long *) esp_ptr;
	int i;

	printk("%s: %04x\n\r",str,nr&0xffff);
    // 下行打印语句显示当前调用进程的CS：EIP、EFLAGS和SS:ESP的值。
    // EIP:\t%04x:%p\n - esp[1]是段选择符(cs)，esp[0]是eip.
    // EFLAGS:\t%p\n - esp[2]是eflags
    // ESP:\t%04x:%p\n - esp[4]是源ss，esp[3]是源esp
	printk("EIP:\t%04x:%p\nEFLAGS:\t%p\nESP:\t%04x:%p\n",
		esp[1],esp[0],esp[2],esp[4],esp[3]);
	printk("fs: %04x\n",_fs());
	printk("base: %p, limit: %p\n",get_base(current->ldt[1]),get_limit(0x17));
	if (esp[4] == 0x17) {
		printk("Stack: ");
		for (i=0;i<4;i++)
			printk("%p ",get_seg_long(0x17,i+(long *)esp[3]));
		printk("\n");
	}
	str(i);                 // 取当前运行任务的任务号
	printk("Pid: %d, process nr: %d\n\r",current->pid,0xffff & i);
	for(i=0;i<10;i++)
		printk("%02x ",0xff & get_seg_byte(esp[1],(i+(char *)esp[0])));
	printk("\n\r");
	do_exit(11);		/* play segment exception */
}

// 下面do开头的函数是asm.s中对应中断处理程序调用的C函数
void do_double_fault(long esp, long error_code)
{
	die("double fault",esp,error_code);
}

void do_general_protection(long esp, long error_code)
{
	die("general protection",esp,error_code);
}

void do_divide_error(long esp, long error_code)
{
	die("divide error",esp,error_code);
}

void do_int3(long * esp, long error_code,
		long fs,long es,long ds,
		long ebp,long esi,long edi,
		long edx,long ecx,long ebx,long eax)
{
	int tr;

	__asm__("str %%ax":"=a" (tr):"0" (0));
	printk("eax\t\tebx\t\tecx\t\tedx\n\r%8x\t%8x\t%8x\t%8x\n\r",
		eax,ebx,ecx,edx);
	printk("esi\t\tedi\t\tebp\t\tesp\n\r%8x\t%8x\t%8x\t%8x\n\r",
		esi,edi,ebp,(long) esp);
	printk("\n\rds\tes\tfs\ttr\n\r%4x\t%4x\t%4x\t%4x\n\r",
		ds,es,fs,tr);
	printk("EIP: %8x   CS: %4x  EFLAGS: %8x\n\r",esp[0],esp[1],esp[2]);
}

void do_nmi(long esp, long error_code)
{
	die("nmi",esp,error_code);
}

void do_debug(long esp, long error_code)
{
	die("debug",esp,error_code);
}

void do_overflow(long esp, long error_code)
{
	die("overflow",esp,error_code);
}

void do_bounds(long esp, long error_code)
{
	die("bounds",esp,error_code);
}

void do_invalid_op(long esp, long error_code)
{
	die("invalid operand",esp,error_code);
}

void do_device_not_available(long esp, long error_code)
{
	die("device not available",esp,error_code);
}

void do_coprocessor_segment_overrun(long esp, long error_code)
{
	die("coprocessor segment overrun",esp,error_code);
}

void do_invalid_TSS(long esp,long error_code)
{
	die("invalid TSS",esp,error_code);
}

void do_segment_not_present(long esp,long error_code)
{
	die("segment not present",esp,error_code);
}

void do_stack_segment(long esp,long error_code)
{
	die("stack segment",esp,error_code);
}

void do_coprocessor_error(long esp, long error_code)
{
	if (last_task_used_math != current)
		return;
	die("coprocessor error",esp,error_code);
}

void do_reserved(long esp, long error_code)
{
	die("reserved (15,17-47) error",esp,error_code);
}

// 异常(陷阱)中断程序初始化子程序。设置他们的中断调用门(中断向量)。
// set_trap_gate()与set_system_gate()都使用了中断描述符表IDT中的陷阱门(Trap Gate),
// 他们之间的主要区别在于前者设置的特权级为0，后者是3.因此断点陷阱中断int3、溢出中断
// overflow和边界出错中断bounds可以由任何程序产生。
// 这两个函数均是嵌入式汇编宏程序(include/asm/system.h中)
void trap_init(void)
{
	int i;

    // 设置除操作出错的中断向量值。
	set_trap_gate(0,&divide_error);
	set_trap_gate(1,&debug);
	set_trap_gate(2,&nmi);
	set_system_gate(3,&int3);	/* int3-5 can be called from all */
	set_system_gate(4,&overflow);
	set_system_gate(5,&bounds);
	set_trap_gate(6,&invalid_op);
	set_trap_gate(7,&device_not_available);
	set_trap_gate(8,&double_fault);
	set_trap_gate(9,&coprocessor_segment_overrun);
	set_trap_gate(10,&invalid_TSS);
	set_trap_gate(11,&segment_not_present);
	set_trap_gate(12,&stack_segment);
	set_trap_gate(13,&general_protection);
	set_trap_gate(14,&page_fault);
	set_trap_gate(15,&reserved);
	set_trap_gate(16,&coprocessor_error);
    // 下面把int17-47的陷阱门先均设置为reserved,以后各硬件初始化时会重新设置自己的陷阱门。
	for (i=17;i<48;i++)
		set_trap_gate(i,&reserved);
    // 设置协处理器中断0x2d(45)陷阱门描述符，并允许其产生中断请求。设置并行口中断描述符。
	set_trap_gate(45,&irq13);
	outb_p(inb_p(0x21)&0xfb,0x21);  // 允许8259A主芯片的IRQ2中断请求。
	outb(inb_p(0xA1)&0xdf,0xA1);    // 允许8259A从芯片的IRQ3中断请求。
	set_trap_gate(39,&parallel_interrupt); // 设置并行口1的中断0x27陷阱门的描述符。
}


void trap_init(void)
{
    int i;

    /*
     * ================================
     * 第一部分：设置 CPU 的异常处理入口
     * ================================
     *
     * 这里的 set_trap_gate(n, &函数名) 表示：
     *
     * 1. 找到 IDT 的第 n 项。
     * 2. 设置门类型为 15，即 32 位陷阱门。
     * 3. 设置 DPL = 0，即用户态不能通过普通软件 INT 指令随意调用。
     * 4. 把对应处理函数的入口地址写入 IDT。
     *
     * 注意：这里设置的是"发生异常后应该去哪里执行"，
     * 并不是在这里真正执行这些异常处理函数。
     */

    set_trap_gate(0,&divide_error);
    /*
     * 中断向量 0：除法错误异常（#DE）。
     *
     * 什么时候发生？
     * CPU 执行 DIV 或 IDIV 指令时，如果除数为 0，
     * 或者计算结果无法装入目标寄存器，就会产生该异常。
     *
     * 举例：
     *     int a = 10;
     *     int b = 0;
     *     int c = a / b;
     *
     * CPU 执行除法指令时发现错误，产生向量 0。
     *
     * CPU 的处理过程：
     * 1. 发现除法错误。
     * 2. 根据向量号 0 查找 IDT[0]。
     * 3. 读取其中的代码段选择子和处理函数偏移地址。
     * 4. 保存必要的执行现场。
     * 5. 跳转到 divide_error 执行。
     *
     * 这是一个故障类异常（Fault），通常返回地址指向
     * 引发异常的那条指令。
     */


    set_trap_gate(1,&debug);
    /*
     * 中断向量 1：调试异常（#DB）。
     *
     * 什么时候发生？
     * CPU 的调试机制检测到特定事件时产生。
     *
     * 例如：
     * 1. 设置单步执行标志 TF，每执行一条指令就触发调试异常。
     * 2. 设置硬件断点，监视某个内存地址或执行位置。
     *
     * 作用：
     * 主要供调试器使用，实现单步执行、硬件断点等功能。
     *
     * 例如 GDB 调试程序时，底层就会利用 CPU 的调试机制。
     *
     * 发生后 CPU 根据 IDT[1] 找到 debug 处理程序。
     */


    set_trap_gate(2,&nmi);
    /*
     * 中断向量 2：不可屏蔽中断（NMI）。
     *
     * 什么时候发生？
     * 外部硬件通过 NMI 引脚向 CPU 发送不可屏蔽中断请求。
     *
     * 它与普通 IRQ 的区别：
     * 普通可屏蔽中断可以通过 EFLAGS.IF = 0 暂时禁止响应。
     * NMI 不受 IF 标志位控制。
     *
     * 所以即使 CPU 正在处理中断，并且 IF = 0，
     * NMI 仍然可以触发。
     *
     * 常用于处理比较紧急的硬件事件，例如某些硬件故障。
     *
     * 发生后 CPU 查找 IDT[2]，进入 nmi 处理程序。
     */


    set_system_gate(3,&int3);
    /*
     * 中断向量 3：断点异常（#BP）。
     *
     * 这里使用 set_system_gate，而不是 set_trap_gate。
     *
     * set_system_gate 的参数：
     *     type = 15（陷阱门）
     *     dpl  = 3
     *
     * 为什么 DPL 设置为 3？
     * 因为用户态程序也需要能够主动触发断点异常。
     *
     * 例如：
     *     int3
     *
     * 这是专门用于设置断点的单字节指令。
     *
     * 当 CPU 执行 int3 时：
     * 1. 产生向量 3。
     * 2. 查找 IDT[3]。
     * 3. 进入 int3 处理程序。
     *
     * 调试器可以利用它在程序中设置软件断点。
     *
     * 注意：
     * DPL = 3 允许用户态通过软件 INT 机制调用这个门，
     * 并不意味着用户态可以直接修改 IDT。
     */


    set_system_gate(4,&overflow);
    /*
     * 中断向量 4：溢出异常（#OF）。
     *
     * 什么时候发生？
     * CPU 执行 INTO 指令时，如果 EFLAGS 中的 OF 位为 1，
     * 就会产生溢出异常。
     *
     * OF = Overflow Flag，即溢出标志位。
     *
     * 举例：
     * 有符号数运算结果超出了目标数据类型能够表示的范围，
     * CPU 可能将 OF 置为 1。
     *
     * 但注意：
     * 不是所有发生溢出的加减法都会自动产生异常。
     * 通常需要执行 INTO 指令来检查 OF。
     *
     * 这里 DPL = 3，允许用户态程序通过 INTO 或软件 INT 4
     * 触发对应的处理入口。
     */


    set_system_gate(5,&bounds);
    /*
     * 中断向量 5：边界范围异常（#BR）。
     *
     * 什么时候发生？
     * CPU 执行 BOUND 指令时，如果检查到数组下标等数值
     * 超出了规定的上下界，就会产生该异常。
     *
     * 举例：
     * 假设规定数组下标只能在 0～9 之间，
     * 结果程序访问时使用了 12，
     * BOUND 指令检查后就可能触发向量 5。
     *
     * 作用：
     * 用于进行边界检查，防止访问超出规定范围的数据。
     *
     * 这里 DPL = 3，允许用户态程序使用对应的软件中断入口。
     */


    set_trap_gate(6,&invalid_op);
    /*
     * 中断向量 6：无效操作码异常（#UD）。
     *
     * 什么时候发生？
     * CPU 发现当前执行的指令编码不合法，
     * 或者当前 CPU 不支持该指令时，可能产生该异常。
     *
     * 例如：
     * 程序中的机器码被破坏，CPU 解码时发现无法识别。
     *
     * CPU 无法正常执行该指令，于是进入 IDT[6]，
     * 执行 invalid_op 处理程序。
     */


    set_trap_gate(7,&device_not_available);
    /*
     * 中断向量 7：设备不可用异常（#NM）。
     *
     * 这里主要与早期 x86 的数学协处理器、FPU 有关。
     *
     * FPU：Floating Point Unit，浮点运算单元。
     *
     * 什么时候发生？
     * 例如 CPU 检测到 CR0 中的相关控制位设置后，
     * 程序尝试执行浮点运算指令，就可能产生 #NM。
     *
     * 操作系统可以利用这个异常实现协处理器状态的管理，
     * 例如在任务切换后，按需恢复当前任务的浮点运算环境。
     *
     * Linux 0.11 中也利用它处理数学协处理器相关问题。
     */


    set_trap_gate(8,&double_fault);
    /*
     * 中断向量 8：双重故障异常（#DF）。
     *
     * 什么时候发生？
     * CPU 在处理一个异常的过程中，又遇到某些无法正常处理的
     * 第二个异常，导致无法继续正常完成原来的异常处理，
     * 就可能产生双重故障。
     *
     * 举例：
     * 原本程序发生异常，CPU 准备进入异常处理程序，
     * 但在进入处理程序的过程中又遇到严重的段或栈错误，
     * CPU 可能产生双重故障。
     *
     * 它属于严重异常。
     *
     * 如果双重故障本身也无法正常处理，CPU 可能发生
     * 三重故障，导致处理器复位。
     */


    set_trap_gate(9,&coprocessor_segment_overrun);
    /*
     * 中断向量 9：协处理器段超越异常。
     *
     * 这是早期 x86 与 8087 数学协处理器配合时遗留的机制。
     *
     * 主要涉及协处理器访问内存时发生的段边界问题。
     *
     * 在后来的 x86 处理器中，这个向量已经不再作为
     * 原来意义上的协处理器段超越异常使用。
     *
     * Linux 0.11 仍然为这个历史兼容向量设置了处理入口。
     */


    set_trap_gate(10,&invalid_TSS);
    /*
     * 中断向量 10：无效 TSS 异常（#TS）。
     *
     * TSS：Task State Segment，任务状态段。
     *
     * 你之前学过 Linux 0.11 的 task_struct、TSS 和任务切换。
     *
     * CPU 在进行任务切换，或者使用 TSS 中的信息时，
     * 如果发现 TSS 选择子、描述符或相关状态不合法，
     * 就可能产生这个异常。
     *
     * 例如：
     * 任务切换时，目标 TSS 描述符无效。
     *
     * 发生后进入 invalid_TSS 处理程序。
     */


    set_trap_gate(11,&segment_not_present);
    /*
     * 中断向量 11：段不存在异常（#NP）。
     *
     * 什么时候发生？
     * 程序试图使用某个段选择子访问一个段，
     * 但是对应的段描述符 Present 位 P = 0，
     * CPU 就可能产生该异常。
     *
     * 注意：
     * 这里的段可以是代码段、数据段或者系统段，
     * 具体取决于访问方式。
     *
     * 发生后进入 segment_not_present 处理程序。
     */


    set_trap_gate(12,&stack_segment);
    /*
     * 中断向量 12：栈段异常（#SS）。
     *
     * 什么时候发生？
     * CPU 在执行栈操作时，发现栈段相关问题，
     * 就可能产生这个异常。
     *
     * 例如：
     * 1. 栈访问超出了栈段允许的范围。
     * 2. 栈段描述符不存在或不满足相关要求。
     *
     * 你之前学过 SS、ESP 和栈的工作方式，
     * 这里可以联系起来理解。
     *
     * CPU 发现当前栈操作不合法，就进入 stack_segment。
     */


    set_trap_gate(13,&general_protection);
    /*
     * 中断向量 13：一般保护异常（#GP）。
     *
     * 这是保护模式下非常重要的一种异常。
     *
     * 什么时候发生？
     * 当程序违反 CPU 的保护机制时，就可能产生 #GP。
     *
     * 例如：
     * 1. 使用不合法的段选择子。
     * 2. 违反段访问权限。
     * 3. 试图在用户态执行某些特权指令。
     * 4. 某些非法的门描述符访问。
     *
     * 举例：
     * 用户态程序试图直接执行修改 CR0 的特权操作，
     * CPU 就会阻止它，并产生一般保护异常。
     *
     * 这体现了 CPU 的硬件保护机制：
     * 用户程序不能随意操作内核资源。
     */


    set_trap_gate(14,&page_fault);
    /*
     * 中断向量 14：页故障异常（#PF）。
     *
     * 这是你之前学习分页机制时接触过的重要内容。
     *
     * 什么时候发生？
     * CPU 访问某个线性地址时，经过页表转换，
     * 发现页表项不满足访问要求，就可能产生缺页异常。
     *
     * 例如：
     * 1. 页表项 Present = 0，页面不存在。
     * 2. 用户态试图访问内核页面。
     * 3. 对只读页面进行不允许的写操作。
     *
     * 发生时：
     *
     * 第一步：
     * CPU 将引发故障的线性地址写入 CR2。
     *
     * 第二步：
     * CPU 根据异常向量 14 查找 IDT[14]。
     *
     * 第三步：
     * 进入 page_fault 处理程序。
     *
     * 第四步：
     * Linux 根据 CR2 中的地址和错误码判断故障原因。
     *
     * 如果是可以处理的缺页，例如需要从磁盘调入页面，
     * 内核可能完成页面分配或调入，然后返回原程序重新执行。
     *
     * 如果是非法访问，则可能向进程发送 SIGSEGV 等信号。
     *
     * 注意：不是所有页故障都代表程序出错，
     * 有些页故障是操作系统正常管理虚拟内存的手段。
     */


    set_trap_gate(15,&reserved);
    /*
     * 中断向量 15：保留异常向量。
     *
     * 在当时的 80386 异常向量定义中，
     * 15 是保留给处理器使用的向量。
     *
     * Linux 0.11 为它设置 reserved 处理入口，
     * 防止意外进入未设置的处理位置。
     */


    set_trap_gate(16,&coprocessor_error);
    /*
     * 中断向量 16：协处理器错误（#MF）。
     *
     * 主要与数学协处理器/FPU 的浮点运算错误有关。
     *
     * 例如：
     * 浮点运算出现异常情况，协处理器报告错误，
     * CPU 在检测到相关状态后产生异常。
     *
     * Linux 进入 coprocessor_error 处理程序，
     * 对浮点运算错误进行处理。
     *
     * 注意：现代 x86 中通常称为 x87 FPU 浮点异常。
     */


    /*
     * ================================
     * 第二部分：给其他中断向量设置默认处理入口
     * ================================
     */

    for (i=17;i<48;i++)
        set_trap_gate(i,&reserved);

    /*
     * 将 IDT[17] 到 IDT[47] 全部设置为陷阱门，
     * 处理函数统一指向 reserved。
     *
     * 为什么要这样做？
     *
     * IDT 是一个中断向量表。
     * 如果某个中断向量没有设置有效的处理入口，
     * CPU 收到对应中断后就可能无法正常进入处理程序。
     *
     * 所以 Linux 先给这些位置设置一个默认入口。
     *
     * 以后初始化具体硬件设备时，
     * 再把对应向量替换成真正的硬件中断处理程序。
     *
     * 例如：
     * 定时器、键盘、软盘、硬盘等设备，
     * 都会在后续初始化过程中设置自己的中断入口。
     *
     * 注意：
     * 这里设置的是 IDT 的默认入口，
     * 并不是说所有这些向量现在都已经有硬件中断产生。
     */


    /*
     * ================================
     * 第三部分：设置数学协处理器中断
     * ================================
     */

    set_trap_gate(45,&irq13);

    /*
     * 中断向量 45，也就是十六进制 0x2D。
     *
     * 这里设置的是 IRQ13 对应的处理入口。
     *
     * IRQ13 是早期 PC 中数学协处理器相关的中断请求。
     *
     * 这里要区分两个编号：
     *
     * IRQ13：硬件中断控制器中的中断请求编号。
     * 45：CPU 使用的 IDT 中断向量号。
     *
     * Linux 0.11 将它们映射为：
     *
     * IRQ13 -> 0x2D -> 十进制 45
     *
     * CPU 最终通过 IDT[45] 找到 irq13。
     */


    /*
     * ================================
     * 第四部分：配置 8259A 中断控制器
     * ================================
     *
     * 8259A 是早期 PC 使用的可编程中断控制器（PIC）。
     *
     * 它负责接收外部设备的 IRQ 请求，
     * 并向 CPU 转发中断请求。
     *
     * 早期 PC 通常使用两片 8259A：
     *
     * 主片：处理 IRQ0～IRQ7。
     * 从片：处理 IRQ8～IRQ15。
     *
     * 从片通过主片的 IRQ2 接入主片。
     */


    outb_p(inb_p(0x21)&0xfb,0x21);

    /*
     * 这一句是对 8259A 主片的中断屏蔽寄存器 IMR 进行操作。
     *
     * 0x21：主片的数据端口，用于读取/写入 IMR。
     *
     * inb_p(0x21)：
     * 从端口 0x21 读取当前主片的中断屏蔽寄存器。
     *
     * 读取的结果是一个 8 位数。
     *
     * 每一位对应一个 IRQ：
     *
     * bit 0 -> IRQ0
     * bit 1 -> IRQ1
     * bit 2 -> IRQ2
     * ...
     * bit 7 -> IRQ7
     *
     * IMR 中：
     * 1 = 屏蔽对应 IRQ
     * 0 = 允许对应 IRQ
     *
     * 再看：
     *
     * 0xfb = 11111011（二进制）
     *
     * 0xfb 的 bit 2 为 0，其余位为 1。
     *
     * 原来的 IMR 与 0xfb 进行按位与：
     *
     * inb_p(0x21) & 0xfb
     *
     * 相当于强制把 bit 2 清零，
     * 其他位保持原来的状态。
     *
     * 为什么要清除 bit 2？
     *
     * 因为主片的 IRQ2 是从片 8259A 的级联通道。
     *
     * 从片产生 IRQ8～IRQ15 中断时，
     * 需要通过主片 IRQ2 向 CPU 转发。
     *
     * 如果主片屏蔽 IRQ2，
     * 从片的中断请求就无法正常传递到 CPU。
     *
     * 最后：
     * outb_p(结果, 0x21)
     *
     * 将修改后的屏蔽寄存器写回主片。
     *
     * inb_p 和 outb_p 是带 I/O 延迟的端口读写操作，
     * 用于适应早期硬件的时序要求。
     */


    outb(inb_p(0xA1)&0xdf,0xA1);

    /*
     * 这一句是对 8259A 从片的中断屏蔽寄存器 IMR 进行操作。
     *
     * 0xA1：从片的数据端口。
     *
     * inb_p(0xA1)：
     * 读取从片当前的中断屏蔽状态。
     *
     * 从片的 8 个位分别对应：
     *
     * bit 0 -> IRQ8
     * bit 1 -> IRQ9
     * bit 2 -> IRQ10
     * bit 3 -> IRQ11
     * bit 4 -> IRQ12
     * bit 5 -> IRQ13
     * bit 6 -> IRQ14
     * bit 7 -> IRQ15
     *
     * 0xdf = 11011111（二进制）
     *
     * bit 5 为 0。
     *
     * 与原来的 IMR 进行按位与：
     *
     * inb_p(0xA1) & 0xdf
     *
     * 强制将 bit 5 清零，其余位保持不变。
     *
     * 也就是：
     * 解除对从片 IRQ13 的屏蔽。
     *
     * 为什么要允许 IRQ13？
     *
     * 因为前面已经设置了：
     *
     * set_trap_gate(45,&irq13);
     *
     * 现在又允许 8259A 从片接收 IRQ13 请求，
     * 这样数学协处理器的 IRQ13 才能真正被 CPU 响应。
     *
     * 注意：
     * 8259A 从片的 IRQ13 对应主片的 IRQ2 级联通道，
     * 所以前面还必须解除主片 IRQ2 的屏蔽。
     */


    /*
     * ================================
     * 第五部分：设置并行端口中断入口
     * ================================
     */

    set_trap_gate(39,&parallel_interrupt);

    /*
     * 中断向量 39，也就是十六进制 0x27。
     *
     * 39 - 32 = 7。
     *
     * Linux 0.11 将主片的硬件 IRQ0～IRQ7
     * 映射到 CPU 中断向量 0x20～0x27。
     *
     * 因此：
     *
     * IRQ7 -> 0x27 -> 十进制 39
     *
     * 早期 PC 中 IRQ7 通常用于并行端口等设备。
     *
     * 这里把 IDT[39] 的处理入口设置为：
     *
     * parallel_interrupt
     *
     * 当 CPU 收到对应的 IRQ7 请求时，
     * 就可以通过 IDT[39] 进入 parallel_interrupt。
     *
     * 注意：
     * 这里仅设置了 IDT 的中断入口，
     * 并没有在这里解除主片 IRQ7 的屏蔽。
     *
     * IRQ7 是否真正允许，还取决于 8259A 主片 IMR
     * 中 bit 7 的状态，以及并行端口自身的中断配置。
     */
}