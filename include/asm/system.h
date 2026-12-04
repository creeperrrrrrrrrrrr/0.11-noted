#define move_to_user_mode() \
__asm__ ("movl %%esp,%%eax\n\t" \       //把当前内核栈顶地址保存到 EAX，马上要构造用户态的 ESP，而用户态切换之后还需要继续使用原来的栈顶地址作为用户栈顶。
	"pushl $0x17\n\t" \                 //把 0x17 压入内核栈。0x17 是用户数据段选择子：0x17=0000000000010111_2，rpl=3.ti=0表示查gdt，索引号=2，对应用户数据段
	"pushl %%eax\n\t" \                 //把刚才保存的 ESP 压入栈中。这个值将来会成为用户态的 ESP。
	"pushfl\n\t" \                      //把当前 EFLAGS 寄存器压入栈中，eflag记录着cpu的一些状态信息
	"pushl $0x0f\n\t" \                 // 压入用户代码段选择子，对应着gdt一号描述符，rpl等于3，也就是用户代码段
	"pushl $1f\n\t" \                   //这个之前提过，向前寻找最近的1标识，将来成为用户态的eip
	"iret\n" \                          //这时候栈从高往低分别是1的地址作为用户态eip，0x0f是用户态cs，eflags是用户态Eflags，原来的eip是用户态eip，0x17是用户态ss，这里的五个数据虽然都是4字节压栈但是csss选择子都只有第十六位有效
	                                    //这时候执行iret，cpu会从栈中从高到低依次取出五个组织，由于目标cs的rpl是3，cpu发现这是从特权级0返回到3，于是执行特权级切换
	"1:\tmovl $0x17,%%eax\n\t" \
	"movw %%ax,%%ds\n\t" \
	"movw %%ax,%%es\n\t" \
	"movw %%ax,%%fs\n\t" \
	"movw %%ax,%%gs" \
	:::"ax")
//内核态和用户态由CPU 当前代码段寄存器 CS 中的 RPL 和当前特权级 CPL 共同决定，其中 CPL 才是 CPU 当前正在执行的特权级，与cs寄存器的低两位对应，一般表示rpl字段，正常执行的过程中也反映了当前的cpl
//段选择子里index决定了查哪个描述符，ti决定了查gdt还是ldt，rpl决定了请求特权级
//当特权级没有变化的时候例如cpu执行中断eflags。cs。和eip，然后执行iret恢复这三个值，不需要恢复ss和esp，因为没有切换特权级原来的栈还在使用。
//当当前的cpl和返回目标的cpl不同时，内核处理完系统调用返回用户程序时不仅要知道用户程序从哪里继续执行还需要知道用户程序使用什么代码段，还有用户程序的标志寄存器是什么状态，还要知道用户使用的什么栈段和用户的栈顶在哪里，
//因此需要恢复五个值，eip cs eflags esp ss
//之前总结过内存排布，前1m是内核代码段，然后是缓冲区，然后主内存里会分配taskunion和用户栈，内核栈在taskunion里，用户栈不在
//







#define sti() __asm__ ("sti"::)
#define cli() __asm__ ("cli"::)
#define nop() __asm__ ("nop"::)

#define iret() __asm__ ("iret"::)





#define 1111_set_gate(gate_addr,type,dpl,addr) \
/*
 * 功能：在 IDT（中断描述符表）中设置一个门描述符。
 *
 * 一个 IDT 门描述符占 8 字节，结构如下：
 *
 * gate_addr + 0：偏移地址低 16 位
 * gate_addr + 2：代码段选择子（这里是 0x0008）
 * gate_addr + 4：属性和门类型
 * gate_addr + 6：偏移地址高 16 位
 *
 * 参数：
 * gate_addr：要设置的 IDT 门描述符的内存地址
 * type：门描述符类型
 * dpl：描述符特权级
 * addr：中断处理程序的入口地址
 *
 * GCC 内联汇编基本格式：
 *
 * __asm__ (
 *     "汇编指令"
 *     : 输出操作数
 *     : 输入操作数
 *     : 被破坏的寄存器
 * );
 *
 * 这里输出操作数为空，输入操作数有 5 个，
 * 没有单独声明 clobber。
 */

__asm__ ("movw %%dx,%%ax\n\t" \
    /*
     * 第一条指令：
     * movw %%dx,%%ax
     *
     * movw：表示复制 16 位数据。
     * %%dx：表示真正的 DX 寄存器。
     * %%ax：表示真正的 AX 寄存器。
     *
     * 为什么写两个 %？
     * 因为 GCC 内联汇编中，单个 % 用于引用操作数编号，
     * 两个 %% 才表示真正的 CPU 寄存器。
     *
     * 前面的输入约束 "d"((char *)addr) 已经规定：
     * EDX = addr。
     *
     * 所以：
     * DX = addr 的低 16 位。
     *
     * 执行后：
     * EAX 原本 = 0x00080000
     * EAX 现在 = 0x0008xxxx
     *
     * 高 16 位 0x0008：代码段选择子。
     * 低 16 位 xxxx：中断处理程序地址的低 16 位。
     *
     * 注意：这里只修改 EAX 的低 16 位，
     * EAX 的高 16 位保持不变。
     */ \
    "movw %0,%%dx\n\t" \
    /*
     * 第二条指令：
     * movw %0,%%dx
     *
     * %0 表示第 0 个输入操作数。
     * 对应下面的：
     *
     * "i" ((short)(0x8000+(dpl<<13)+(type<<8)))
     *
     * i 是 GCC 的立即数约束，要求这个值在编译时能够确定。
     *
     * 这里计算门描述符的属性：
     *
     * 0x8000：设置 Present 位，表示描述符有效。
     *
     * dpl << 13：
     * 将 DPL 放到第 13、14 位。
     *
     * type << 8：
     * 将门类型放到第 8～11 位。
     *
     * 例如：
     * dpl = 0，type = 14
     *
     * 属性值 = 0x8000 + 0 + 0x0E00
     *         = 0x8E00
     *
     * 最终把这个 16 位属性值放进 DX。
     *
     * 注意：这里只修改 EDX 的低 16 位，
     * EDX 的高 16 位仍然保留 addr 的高 16 位。
     *
     * 此时：
     * EAX = 代码段选择子 + addr低16位
     * EDX = addr高16位 + 属性值
     */ \
    "movl %%eax,%1\n\t" \
    /*
     * 第三条指令：
     * movl %%eax,%1
     *
     * movl：表示复制 32 位数据，也就是 4 字节。
     *
     * %%eax：前面已经拼接好的 EAX。
     *
     * %1：表示第 1 个输入操作数。
     * 对应下面的：
     *
     * "o" (*((char *)(gate_addr)))
     *
     * 先看：
     * (char *)gate_addr
     *
     * 将 gate_addr 转换为字符指针。
     * 因为 char * 每次增加 1，地址就增加 1 字节。
     *
     * 再看：
     * *((char *)gate_addr)
     *
     * 表示访问 gate_addr 指向的内存位置。
     *
     * o 是 GCC 的内存约束，要求使用偏移寻址形式。
     *
     * 这里最终表示门描述符的起始内存位置。
     *
     * 执行后：
     * 将 EAX 的 4 个字节写入 gate_addr 开始的内存。
     *
     * 内存布局：
     * gate_addr + 0：addr 低 16 位
     * gate_addr + 2：代码段选择子 0x0008
     *
     * 至此，门描述符前 4 字节写入完成。
     */ \
    "movl %%edx,%2" \
    /*
     * 第四条指令：
     * movl %%edx,%2
     *
     * %%edx：前面已经拼接好的 EDX。
     *
     * %2：表示第 2 个输入操作数。
     * 对应下面的：
     *
     * "o" (*(4+(char *)(gate_addr)))
     *
     * 先将 gate_addr 转换成 char *，
     * 再加 4，表示向后移动 4 个字节。
     *
     * 因此这里指向门描述符的后 4 字节。
     *
     * movl 将 EDX 的 32 位数据写入：
     *
     * gate_addr + 4 开始的 4 字节内存。
     *
     * 内存布局：
     * gate_addr + 4：属性和门类型
     * gate_addr + 6：addr 高 16 位
     *
     * 至此，IDT 门描述符的 8 字节全部写入完成。
     */ \
    : \
    /*
     * 输出操作数部分为空。
     *
     * 这里没有通过 GCC 声明的输出操作数返回结果。
     * 但是不代表没有修改内存。
     *
     * 上面的 movl 指令直接向 IDT 对应的内存地址写入数据。
     */ \
    : "i" ((short) (0x8000+(dpl<<13)+(type<<8))), \
    /*
     * 第 0 个输入操作数：
     *
     * "i"：立即数约束。
     *
     * 计算门描述符的属性值：
     * 0x8000：Present 位。
     * dpl << 13：DPL 特权级。
     * type << 8：门类型。
     *
     * 最终供汇编中的 %0 使用。
     */ \
    "o" (*((char *) (gate_addr))), \
    /*
     * 第 1 个输入操作数：
     *
     * "o"：偏移寻址内存操作数约束。
     *
     * 表示 gate_addr 开始的位置。
     *
     * 最终供汇编中的 %1 使用。
     *
     * movl %%eax,%1：
     * 把 EAX 写入门描述符前 4 字节。
     */ \
    "o" (*(4+(char *) (gate_addr))), \
    /*
     * 第 2 个输入操作数：
     *
     * "o"：偏移寻址内存操作数约束。
     *
     * 这里 gate_addr + 4 表示门描述符后 4 字节。
     *
     * 最终供汇编中的 %2 使用。
     *
     * movl %%edx,%2：
     * 把 EDX 写入门描述符后 4 字节。
     */ \
    "d" ((char *) (addr)), \
    /*
     * 第 3 个输入操作数：
     *
     * "d"：要求 GCC 将这个输入放入 EDX。
     *
     * (char *)addr：中断处理程序入口地址。
     *
     * 因此执行汇编前：
     * EDX = addr。
     *
     * 后面通过：
     * movw %%dx,%%ax
     * 将 addr 的低 16 位复制到 AX。
     *
     * EDX 的高 16 位则暂时保留，
     * 后面用于构造门描述符的偏移地址高 16 位。
     */ \
    "a" (0x00080000) \
    /*
     * 第 4 个输入操作数：
     *
     * "a"：要求 GCC 将这个输入放入 EAX。
     *
     * 0x00080000 的 32 位布局：
     *
     * 高 16 位：0x0008
     * 低 16 位：0x0000
     *
     * 高 16 位 0x0008 是代码段选择子。
     * 低 16 位暂时清零，等待后面填入 addr 的低 16 位。
     *
     * 所以执行汇编前：
     * EAX = 0x00080000。
     *
     * 注意：这里的 0x0008 是代码段选择子，
     * 对应 Linux 0.11 中内核代码段的选择子。
     */
    );






#define 1111_set_gate(gate_addr,type,dpl,addr) \   //一个idt八字节，分别是偏移地址低十六位，代码段选择子，属性和类型，偏移地址高十六位
__asm__ ("movw %%dx,%%ax\n\t" \
	"movw %0,%%dx\n\t" \
	"movl %%eax,%1\n\t" \
	"movl %%edx,%2" \
	: \
	: "i" ((short) (0x8000+(dpl<<13)+(type<<8))), \
	"o" (*((char *) (gate_addr))), \
	"o" (*(4+(char *) (gate_addr))), \
	"d" ((char *) (addr)),"a" (0x00080000))

	//为什么要使用内联汇编 
	//可以更直观的控制特定的寄存器
	//内联汇编是汇编指令：输出：输入：被破坏的寄存器
	//字符也是约束符，r是使用通用寄存器，a是必须使用eax。bcdsd同理，i是立即数，就是编译时就能确定的数量，m是内存操作数，要求操作数位于内存中，o是偏移地址内存操作数，要求能通过基址加偏移地址等形式进行访问的内存地址。
	//=表示这个操作数是只写的输出操作数，r 【a】是输入，放入通用寄存器，=r【a】是输出，放入通用寄存器，+r【a】即使输入又是输出

	//idt一个门描述符占用八字节，01是偏移地址第十六位，23是代码段选择子，45是属性和类型，67是偏移地址高十六位
	//
	
//_set_gate(gate_addr, type, dpl, addr)
#define set_intr_gate(n,addr) \   //中断门，进中断门后cpu自动清除eflag里的if位，不允许中断打扰
	_set_gate(&idt[n],14,0,addr)//14门类型是32位中断门，0代表只有特权级0（内核特权级）可以通过软件int调用这个门，

#define set_trap_gate(n,addr) \   //陷阱门，不会清楚eflag里的if位，如果进陷阱前允许中断，进陷阱后也允许
	_set_gate(&idt[n],15,0,addr)  //dpl

#define set_system_gate(n,addr) \   //dpl等于3表示允许用户态通过软件int指令调用这个门，比如int80
	_set_gate(&idt[n],15,3,addr)

#define _set_seg_desc(gate_addr,type,dpl,base,limit) {\
	*(gate_addr) = ((base) & 0xff000000) | \
		(((base) & 0x00ff0000)>>16) | \
		((limit) & 0xf0000) | \
		((dpl)<<13) | \
		(0x00408000) | \
		((type)<<8); \
	*((gate_addr)+1) = (((base) & 0x0000ffff)<<16) | \
		((limit) & 0x0ffff); }

#define _set_tssldt_desc(n,addr,type) \
__asm__ ("movw $104,%1\n\t" \
	"movw %%ax,%2\n\t" \
	"rorl $16,%%eax\n\t" \
	"movb %%al,%3\n\t" \
	"movb $" type ",%4\n\t" \
	"movb $0x00,%5\n\t" \
	"movb %%ah,%6\n\t" \
	"rorl $16,%%eax" \
	::"a" (addr), "m" (*(n)), "m" (*(n+2)), "m" (*(n+4)), \
	 "m" (*(n+5)), "m" (*(n+6)), "m" (*(n+7)) \
	)

#define set_tss_desc(n,addr) _set_tssldt_desc(((char *) (n)),((int)(addr)),"0x89")
#define set_ldt_desc(n,addr) _set_tssldt_desc(((char *) (n)),((int)(addr)),"0x82")

