;*******************************************************************
;*功能：boot目录为系统引导汇编程序
;*******************************************************************/

/*
 *  linux/boot/head.s
 *
 *  (C) 1991  Linus Torvalds
 */

/*
 *  head.s contains the 32-bit startup code.
 *
 * NOTE!!! Startup happens at absolute address 0x00000000, which is also where
 * the page directory will exist. The startup code will be overwritten by
 * the page directory.
 */
.text
.globl idt,gdt,pg_dir,tmp_floppy_area   ！globe的意思是把指定的符号作为全局符号，让其他目标文件也可以看到
pg_dir:                         ！页目录表    标签就是给当前代码或数据所在的内存位置起一个名字。代表着后面第一行指令所在的位置
.globl startup_32
startup_32:                     ！这里两个标签连续出现中间没有出现任何数据和指令说明他们的地址实际上相同，因为后续建立分页机制时会把这个位置当成启动代码使用又把页目录放到这个位置
	movl $0x10,%eax    ！movl是传送32位数据
	mov %ax,%ds        ！ax是eax的低十六位，因为ds只有十六位所以使用ax
	mov %ax,%es        ！ds默认数据段es附加数据段fsgs另外两个数据段寄存器，后续通过这些段寄存器访问内存的时候就可以直接使用他们指向的内核数据段
	mov %ax,%fs        ！刚刚进入start up 32，cpu处于保护模式，但是需要确保数据段寄存器有正确的段选择子，栈段寄存器ss正确，esp指向可用的栈空间，所以先把环境建立起来
	mov %ax,%gs        ！后续的call指令需要操作esp和eip来记录栈顶位置和执行指令位置，没有可用的栈函数就无法执行，所以第一遍初始化必须在调用函数之前完成
	lss stack_start,%esp ！注意到开头有个标号 _pg_dir。先留个心眼，这个表示页目录，之后在设置分页机制时，页目录会存放在这里，也会覆盖这里的代码。
	                      ！再往下连续五个 mov 操作，分别给 ds、es、fs、gs 这几个段寄存器赋值为 0x10，根据段描述符结构解析，表示这几个段寄存器的值为指向全局描述符表中的第二个段描述符，也就是数据段描述符。
	                      ！最后 lss 指令相当于让 ss:esp 这个栈顶指针指向了 _stack_start 这个标号的位置，lss是一次性设置ss和esp的指针，ss stack segment，决定了当前的栈属于那个段 extend stack pointer记录当前栈顶的位置
						  ！这个指令不仅方便还有特殊的保护语义，加载后处理器会延迟识别部分可屏蔽中断和调试异常，直到下一条指令执行完毕，避免栈段刚切换时受到干扰
	call setup_idt !设置中断描述符表call把下一条指令的地址压入栈中，作为返回地址。跳转到 setup_idt 标签对应的地址执行。
	call setup_gdt ！设置全局描述符表
	movl $0x10,%eax		# reload all the segment registers
	mov %ax,%ds		# after changing gdt. CS was already
	mov %ax,%es		# reloaded in 'setup_gdt'
	mov %ax,%fs
	mov %ax,%gs
	lss stack_start,%esp
	xorl %eax,%eax
1:	incl %eax		# check that A20 really IS enabled          ！数字标签是可以重复使用的，因为可以通过引用方向区分
	movl %eax,0x000000	# loop forever if it isn't
	cmpl %eax,0x100000   ！cmp是比较语法，相同返回1，本质就是做一次减法结果为零zf位就置1，je是判断zf位是不是1
	je 1b     ！1backforward就是往前寻找最近的数字1，1f forward就是往后寻找最近的数字1
	          !它实际上是在检查 A20 地址线是否真正启用。我们从内存的角度看：1. eax 从 0 开始递增。2. 将 eax 的值写入物理地址 0。3. 读取物理地址 1MB（0x100000）的值
			! 4. 比较两处的值。如果 A20 没有开启，访问 1MB 附近的地址可能发生地址回绕，导致地址 0 和地址 1MB 实际指向同一个位置。
			! 写入地址 0 后，地址 1MB 的内容也会变化。
		!于是：
		!cmpl %eax,0x100000
		!je 1b
		!就会发现两处相等，跳转回去继续循环。
		!如果 A20 正常开启，两个地址不再发生这种回绕，比较结果通常就不会相等，程序继续向下执行
		!地址回绕就是想访问大范围地址但是地址线位数不够用导致高位数据丢失，这里是确认cpu是否可以正常方位1mb以上的内存

		！以上的代码两次访问的gdt并非同一个gdt，这里要注意
	        


/*
 * NOTE! 486 should set bit 16, to check for write-protect in supervisor
 * mode. Then it would be unnecessary with the "verify_area()"-calls.
 * 486 users probably want to set the NE (#5) bit also, so as to use
 * int 16 for math errors.这一段是在检查cr0寄存器和cpu是否有浮点运算硬件
 */
	movl %cr0,%eax		# check math chip
	andl $0x80000011,%eax	# Save PG,PE,ET 按位与操作
/* "orl $0x10020,%eax" here for 486 might be good */
	orl $2,%eax		# set MP
	movl %eax,%cr0 #这里的目的，是为后面的数学协处理器检查设置相应的控制状态，同时保留原来的 PG、PE、ET 状态。
	call check_x87
	jmp after_page_tables

/*
 * We depend on ET to be correct. This checks for 287/387.
 */
check_x87:
	fninit
	fstsw %ax
	cmpb $0,%al
	je 1f			/* no coprocessor: have to set bits */
	movl %cr0,%eax
	xorl $6,%eax		/* reset MP, set EM */
	movl %eax,%cr0
	ret
.align 2
1:	.byte 0xDB,0xE4		/* fsetpm for 287, ignored by 387 */
	ret

/*
 *  setup_idt
 *
 *  sets up a idt with 256 entries pointing to
 *  ignore_int, interrupt gates. It then loads
 *  idt. Everything that wants to install itself
 *  in the idt-table may do so themselves. Interrupts
 *  are enabled elsewhere, when we can be relatively
 *  sure everything is ok. This routine will be over-
 *  written by the page tables.
 */
setup_idt:
	lea ignore_int,%edx
	movl $0x00080000,%eax
	movw %dx,%ax		/* selector = 0x0008 = cs */
	movw $0x8E00,%dx	/* interrupt gate - dpl=0, present */

	lea idt,%edi
	mov $256,%ecx
rp_sidt:
	movl %eax,(%edi)
	movl %edx,4(%edi)
	addl $8,%edi
	dec %ecx
	jne rp_sidt
	lidt idt_descr
	ret
！那这段程序的作用就是，设置了 256 个中断描述符，并且让每一个中断描述符中的中断程序例程都指向一个 ignore_int 的函数地址，
！是个默认的中断处理程序，之后会逐渐被各个具体的中断程序所覆盖。比如之后键盘模块会将自己的键盘中断处理程序，覆盖过去。
/*
 *  setup_gdt
 *
 *  This routines sets up a new gdt and loads it.
 *  Only two entries are currently built, the same
 *  ones that were built in init.s. The routine
 *  is VERY complicated at two whole lines, so this
 *  rather long comment is certainly needed :-).
 *  This routine will beoverwritten by the page tables.
 */
setup_gdt:
	lgdt gdt_descr
	ret

/*
 * I put the kernel page tables right after the page directory,
 * using 4 of them to span 16 Mb of physical memory. People with
 * more than 16MB will have to expand this.
 *用了五页实现分页，关联成内核分页用的线性地址转化完正好是物理地址，内核等价于实际操作内存
 */
.org 0x1000
pg0:

.org 0x2000
pg1:

.org 0x3000
pg2:

.org 0x4000
pg3:

.org 0x5000
/*
 * tmp_floppy_area is used by the floppy-driver when DMA cannot
 * reach to a buffer-block. It needs to be aligned, so that it isn't
 * on a 64kB border.
 */
tmp_floppy_area:
	.fill 1024,1,0

after_page_tables:
	pushl $0		# These are the parameters to main :-)
	pushl $0
	pushl $0
	pushl $L6		# return address for main, if it decides to.
	pushl $main  #因为 Linux 准备让分页初始化完成后，直接进入 C 语言编写的 _main 函数。它提前在栈里布置好了函数入口需要的返回地址和参数。这里是压入main的入口地址，不是执行main，等分页结束直接ret回main
	jmp setup_paging  /*ret就是把esp值赋给eip然后运行*/
L6:
	jmp L6			# main should never return here, but
				# just in case, we know what happens.

/* This is the default interrupt "handler" :-) */
int_msg:
	.asciz "Unknown interrupt\n\r"
.align 2
ignore_int:
	pushl %eax
	pushl %ecx
	pushl %edx
	push %ds
	push %es
	push %fs
	movl $0x10,%eax
	mov %ax,%ds
	mov %ax,%es
	mov %ax,%fs
	pushl $int_msg
	call printk
	popl %eax
	pop %fs
	pop %es
	pop %ds
	popl %edx   ！pop和popl是把栈顶址取出给后面这个寄存器，然后栈顶地址往下走相应的长度
	popl %ecx
	popl %eax
	iret


/*
 * Setup_paging
 *
 * This routine sets up paging by setting the page bit
 * in cr0. The page tables are set up, identity-mapping
 * the first 16MB. The pager assumes that no illegal
 * addresses are produced (ie >4Mb on a 4Mb machine).
 *
 * NOTE! Although all physical memory should be identity
 * mapped by this routine, only the kernel page functions
 * use the >1Mb addresses directly. All "normal" functions
 * use just the lower 1Mb, or the local data space, which
 * will be mapped to some other place - mm keeps track of
 * that.
 *
 * For those with more memory than 16 Mb - tough luck. I've
 * not got it, why should you :-) The source is here. Change
 * it. (Seriously - it shouldn't be too difficult. Mostly
 * change some constants etc. I left it at 16Mb, as my machine
 * even cannot be extended past that (ok, but it was cheap :-)
 * I've tried to show which constants to change by having
 * some kind of marker at them (search for "16Mb"), but I
 * won't guarantee that's all :-( )
 */
.align 2
setup_paging:
	movl $1024*5,%ecx		/* 5 pages - pg_dir+4 page tables一个页目录表加4个页表，一页4k一个页目录表1024个表项，映射16mb*/
	xorl %eax,%eax          /*异或清零*/
	xorl %edi,%edi			/* pg_dir is at 0x000 */
	cld;rep;stosl            /*cld清除方向标志df，让字符串操作向高地址方向进行*//*重复执行ecx次，每次写入四字节的0*/
	movl $pg0+7,pg_dir		/* set present bit/user r/w ，项是四个字节，所以加四*/
	movl $pg1+7,pg_dir+4		/*  --------- " " --------- */
	/*末尾三位置1，存在，就是有对应的物理页，读写，置一就是可读写，0是只读缺位中断*/
	movl $pg2+7,pg_dir+8		/*  --------- " " --------- */
	movl $pg3+7,pg_dir+12		/*  --------- " " --------- */
	movl $pg3+4092,%edi
	movl $0xfff007,%eax		/*  16Mb - 4096 + 7 (r/w user,p) */
	std
1:	stosl			/* fill pages backwards - more efficient :-) */
	subl $0x1000,%eax
	jge 1b
	xorl %eax,%eax		/* pg_dir is at 0x0000 */
	movl %eax,%cr3		/* cr3 - page directory start 指向页目录表基址*/
	movl %cr0,%eax /*cr0的pg位置1，以下三行*/
	orl $0x80000000,%eax /*或运算，除了第一位变成1其他的保留*/
	movl %eax,%cr0		/* set paging (PG) bit */
	ret			/* this also flushes prefetch-queue */

.align 2
.word 0
idt_descr:
	.word 256*8-1		# idt contains 256 entries
	.long idt
.align 2
.word 0
gdt_descr:
	.word 256*8-1		# so does gdt (not that that's any
	.long gdt		# magic number, but it works for me :^)

	.align 8
idt:	.fill 256,8,0		# idt is uninitialized

gdt:	.quad 0x0000000000000000	/* NULL descriptor */
	.quad 0x00c09a0000000fff	/* 16Mb */
	.quad 0x00c0920000000fff	/* 16Mb */
	.quad 0x0000000000000000	/* TEMPORARY - don't use */
	.fill 252,8,0			/* space for LDT's and TSS's etc */
！也是有代码段描述符和数据段描述符，然后第四项系统段描述符并没有用到。最后还留了 252 项的空间，这些空间后面会用来放置任务状态段描述符 TSS 和局部描述符 LDT
！因为原来设置的 gdt 是在 setup 程序中，之后这个地方要被缓冲区覆盖掉，所以这里重新设置在 head 程序中，这块内存区域之后就不会被其他程序用到并且覆盖了
！这里第二三项指向的代码段和数据段都是内核使用的段，后续存放的tss任务的处理器状态段task state segment和ldt local descriptor table局部描述符表，tss保存任务状态，ldt描述进程自己的代码段数据段，这些都会放在分配的内核栈中，一个进程分配一个taskstrcut和一个跟随的内核栈，一共4kb