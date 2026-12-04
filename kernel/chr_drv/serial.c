/*
 *  linux/kernel/serial.c
 *
 *  (C) 1991  Linus Torvalds
 */

/*
 *	serial.c
 *
 * This module implements the rs232 io functions
 *	void rs_write(struct tty_struct * queue);
 *	void rs_init(void);
 * and all interrupts pertaining to serial IO.
 */

#include <linux/tty.h>
#include <linux/sched.h>
#include <asm/system.h>
#include <asm/io.h>

#define WAKEUP_CHARS (TTY_BUF_SIZE/4)

extern void rs1_interrupt(void);
extern void rs2_interrupt(void);

// 初始化串行端口
// 设置指定串行端口的传输波特率(2400bps)并允许除了写保持寄存器空以为的所有中断源。
// 另外，在输出2字节的波特率因子时，须首先设置线路控制寄存器DLAB位(位7).
// 参数：port是串行端口基地址，串口1 - 0x3F8; 串口2 - 0x2F8
static void init(int port)
{
    // 设置线路控制寄存器的DLAB位(位7)
	outb_p(0x80,port+3);	/* set DLAB of line control reg */
    // 发送波特率因子低字节，0x30 -> 2400bps
	outb_p(0x30,port);	/* LS of divisor (48 -> 2400 bps */
    // 发送波特率因子高字节，0x00
	outb_p(0x00,port+1);	/* MS of divisor */
    // 复位DLAB位,数据位为8位
	outb_p(0x03,port+3);	/* reset DLAB */
    // 设置DTR,RTS,辅助用户输出2
	outb_p(0x0b,port+4);	/* set DTR,RTS, OUT_2 */
    // 除了写(写保持空)以外，允许所有中断源中断
	outb_p(0x0d,port+1);	/* enable all intrs but writes */
    // 读数据口，以进行复位操作(?)
	(void)inb(port);	/* read data port to reset things (?) */
}

// 初始化串行中断程序和串行接口
// 中断描述符表IDT中的门描述符设置宏set_intr_gate()在include/asm/system.h中实现
void rs_init(void)
{
    // 下面两句用于设置两个串行口的中断门描述符。rsl_interrupt是串口1的中断处理过程指正。
    // 串口1使用的中断是int 0x24，串口2的是int 0x23.
	set_intr_gate(0x24,rs1_interrupt);      // 设置串行口1的中断门向量(IRQ4信号)
    // 第一步：设置串口1的中断门描述符。
    // 0x24 = 十进制36 = 32 + 4，因此对应主8259A的 IRQ4。
    // 当串口1产生中断请求时，CPU根据中断向量号0x24，
    // 到IDT中找到对应的中断门，再跳转到rs1_interrupt执行。
    // set_intr_gate使用的是中断门，CPU进入时会自动清除EFLAGS中的IF位，
    // 暂时禁止可屏蔽硬件中断。
	set_intr_gate(0x23,rs2_interrupt);      // 设置串行口2的中断门向量(IRQ3信号)
	    // 第二步：设置串口2的中断门描述符。
    // 0x23 = 十进制35 = 32 + 3，对应主8259A的 IRQ3。
    // 串口2产生中断请求时，CPU通过IDT[0x23]找到rs2_interrupt。
	init(tty_table[1].read_q.data);         // 初始化串行口1(.data是端口基地址)
	  // 第三步：初始化串口1对应的硬件控制器。
    // tty_table[1].read_q.data保存串口1的I/O端口基地址。
    // init()根据这个基地址，对串口控制器的相关寄存器进行配置，
    // 例如设置波特率、数据位、停止位、校验方式等。
	init(tty_table[2].read_q.data);         // 初始化串行口2
	   // 第四步：初始化串口2对应的硬件控制器。
    // tty_table[2].read_q.data保存串口2的I/O端口基地址。
    // 通过init()完成串口2的硬件参数配置。
	outb(inb_p(0x21)&0xE7,0x21);            // 允许主8259A响应IRQ3、IRQ4中断请求
	  // 第五步：开放主8259A对IRQ3、IRQ4的响应。
    // 0x21是主8259A的中断屏蔽寄存器IMR的数据端口。
    // inb_p(0x21)：读取当前主8259A的IMR。
    // 0xE7 = 1110 0111（二进制）。
    // 原值 & 0xE7，相当于清除bit3和bit4。
    // bit3对应IRQ3，bit4对应IRQ4。
    // 清零表示不屏蔽，允许这两个中断请求被8259A响应。
}

/*
 * This routine gets called when tty_write has put something into
 * the write_queue. It must check wheter the queue is empty, and
 * set the interrupt register accordingly
 *
 *	void _rs_write(struct tty_struct * tty);
 */
void rs_write(struct tty_struct * tty)
{
	cli();
	if (!EMPTY(tty->write_q))
		outb(inb_p(tty->write_q.data+1)|0x02,tty->write_q.data+1);
	sti();
}
