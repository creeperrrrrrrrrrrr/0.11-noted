;*******************************************************************
;*功能：boot目录为系统引导汇编程序
;*******************************************************************/

!
!	setup.s		(C) 1991 Linus Torvalds
!
! setup.s is responsible for getting the system data from the BIOS,
! and putting them into the appropriate places in system memory.
! both setup.s and system has been loaded by the bootblock.
!
! This code asks the bios for memory/disk/other parameters, and
! puts them in a "safe" place: 0x90000-0x901FF, ie where the
! boot-block used to be. It is then up to the protected mode
! system to read them from there before the area is overwritten
! for buffer-blocks.
!

! NOTE! These had better be the same as in bootsect.s!

INITSEG  = 0x9000	! we move boot here - out of the way
SYSSEG   = 0x1000	! system loaded at 0x10000 (65536).
SETUPSEG = 0x9020	! this is the current segment

.globl begtext, begdata, begbss, endtext, enddata, endbss
.text
begtext:
.data
begdata:
.bss
begbss:
.text

entry start
start:

! ok, the read went well so we get current cursor position and save it for
! posterity.

	mov	ax,#INITSEG	! this is done in bootsect already, but...
	mov	ds,ax
	mov	ah,#0x03	! read cursor pos  ah 寄存器被赋值为 0x03 表示显示服务里具体的读取光标位置功能
	xor	bh,bh
	int	0x10		! save it in known place, con_init fetches触发 BIOS 提供的显示服务中断处理程序
	mov	[0],dx		! it from 0x90000.把这个光标位置存储在 [0] 这个内存地址处。
	！注意，前面我们说过，这个内存地址仅仅是偏移地址，还需要加上 ds 这个寄存器里存储的段基址，最终的内存地址是在 0x90000 处，这里存放着光标的位置，以便之后在初始化控制台的时候用到。
! Get memory size (extended mem, kB)获得内存信息

	mov	ah,#0x88
	int	0x15
	mov	[2],ax

! Get video-card data:获取显卡显示模式

	mov	ah,#0x0f
	int	0x10
	mov	[4],bx		! bh = display page
	mov	[6],ax		! al = video mode, ah = window width

! check for EGA/VGA and some config parameters检查显示方式并取参数

	mov	ah,#0x12
	mov	bl,#0x10
	int	0x10
	mov	[8],ax
	mov	[10],bx
	mov	[12],cx

! Get hd0 data获取第一块硬盘的信息

	mov	ax,#0x0000
	mov	ds,ax
	lds	si,[4*0x41]
	mov	ax,#INITSEG
	mov	es,ax
	mov	di,#0x0080
	mov	cx,#0x10
	rep
	movsb

! Get hd1 data获取第二块硬盘的信息

	mov	ax,#0x0000
	mov	ds,ax
	lds	si,[4*0x46]
	mov	ax,#INITSEG
	mov	es,ax
	mov	di,#0x0090
	mov	cx,#0x10
	rep
	movsb

! Check that there IS a hd1 :-)

	mov	ax,#0x01500
	mov	dl,#0x81
	int	0x13
	jc	no_disk1
	cmp	ah,#3
	je	is_disk1
no_disk1:
	mov	ax,#INITSEG
	mov	es,ax
	mov	di,#0x0090
	mov	cx,#0x10
	mov	ax,#0x00
	rep
	stosb
is_disk1:

! now we want to move to protected mode ...

	cli			! no interrupts allowed 这一行表示关闭终端的意思

! first we move the system to it's rightful place

	mov	ax,#0x0000
	cld			! 'direction'=0, movs moves forward
do_move:  ！这一段把内存地址 0x10000 处开始往后一直到 0x90000 的内容，统统复制到内存的最开始的 0 位置，
	mov	es,ax		! destination segment
	add	ax,#0x1000
	cmp	ax,#0x9000
	jz	end_move
	mov	ds,ax		! source segment
	sub	di,di
	sub	si,si
	mov 	cx,#0x8000
	rep
	movsw
	jmp	do_move

! then we load the segment descriptors

end_move:
	mov	ax,#SETUPSEG	! right, forgot this at first. didn't work :-)
	mov	ds,ax
	lidt	idt_48		! load idt with 0,0从这一行开始实模式切换到保护模式，实模式里的寻址还是段基址左移四位加上偏移地址，前面有讲
	lgdt	gdt_48		! load gdt with whatever appropriate把gdt-48放进gdtr寄存器中，这个寄存器告诉cpugdt在内存中的位置
！ds段寄存器在实模式是段基址，保护模式叫段选择子，储存着段描述符的索引，
！通过段描述符索引，可以从全局描述符表gdt找到一个段描述符，描述符里藏着段基址，段基址加偏移地址等于物理地址
! that was painless, now we enable A20下面七行的功能是打开a20地址线，现在还是20位的地址宽度，打开后可以用32位的地址宽度

	call	empty_8042
	mov	al,#0xD1		! command write
	out	#0x64,al
	call	empty_8042
	mov	al,#0xDF		! A20 on
	out	#0x60,al
	call	empty_8042

! well, that went ok, I hope. Now we have to reprogram the interrupts :-(
! we put them right after the intel-reserved hardware interrupts, at
! int 0x20-0x2F. There they won't mess up anything. Sadly IBM really
! messed this up with the original PC, and they haven't been able to
! rectify it afterwards. Thus the bios puts interrupts at 0x08-0x0f,
! which is used for the internal hardware interrupts as well. We just
! have to reprogram the 8259's, and it isn't fun.
！这里是对可编程中断控制器 8259 芯片进行的编程。
！因为中断号是不能冲突的， Intel 把 0 到 0x19 号中断都作为保留中断，比如 0 号中断就规定为除零异常，
！软件自定义的中断都应该放在这之后，但是 IBM 在原 PC 机中搞砸了，跟保留中断号发生了冲突，以后也没有纠正过来，
！所以我们得重新对其进行编程，不得不做，却又一点意思也没有。
	mov	al,#0x11		! initialization sequence
	out	#0x20,al		! send it to 8259A-1
	.word	0x00eb,0x00eb		! jmp $+2, jmp $+2
	out	#0xA0,al		! and to 8259A-2
	.word	0x00eb,0x00eb
	mov	al,#0x20		! start of hardware int's (0x20)
	out	#0x21,al
	.word	0x00eb,0x00eb
	mov	al,#0x28		! start of hardware int's 2 (0x28)
	out	#0xA1,al
	.word	0x00eb,0x00eb
	mov	al,#0x04		! 8259-1 is master
	out	#0x21,al
	.word	0x00eb,0x00eb
	mov	al,#0x02		! 8259-2 is slave
	out	#0xA1,al
	.word	0x00eb,0x00eb
	mov	al,#0x01		! 8086 mode for both
	out	#0x21,al
	.word	0x00eb,0x00eb
	out	#0xA1,al
	.word	0x00eb,0x00eb
	mov	al,#0xFF		! mask off all interrupts for now
	out	#0x21,al
	.word	0x00eb,0x00eb
	out	#0xA1,al

! well, that certainly wasn't fun :-(. Hopefully it works, and we don't
! need no steenking BIOS anyway (except for the initial loading :-).
! The BIOS-routine wants lots of unnecessary data, and it's less
! "interesting" anyway. This is how REAL programmers do it.
!
! Well, now's the time to actually move into protected mode. To make
! things as simple as possible, we do no register set-up or anything,
! we let the gnu-compiled 32-bit programs do that. We just jump to
! absolute address 0x00000, in 32-bit protected mode.
	mov	ax,#0x0001	! protected mode (PE) bit！真正切换模式的一步
	lmsw	ax		! This is it这一行就是将cr寄存器的最后一位置1，实模式被切换到了保护模式，因为cpu是特定设计好的，这个特定寄存器的特定位置1后cpu即开始按照保护模式的状态工作
	                ！lmsw是将源操作数加载到机器状态字，即寄存器 CR0 的位 0 到 15
	jmpi	0,8		! jmp offset 0 of segment 8 (cs) jmpi，后面的 8 表示 cs（代码段寄存器）的值，0 表示偏移地址。请注意，此时已经是保护模式了，之前也说过，保护模式下内存寻址方式变了，段寄存器里的值被当做段选择子。
	                ！对照段选择子的结构，可以知道描述符索引值是 1，也就是要去全局描述符表（gdt）中找第一项段描述符。
					！这里取的就是这个代码段描述符，段基址是 0，偏移也是 0，那加一块就还是 0 咯，所以最终这个跳转指令，就是跳转到内存地址的 0 地址处，开始执行。
					！结合之前的内存排布方式看，零地址处就是操作系统全部代码的 system 这个大模块，system 模块怎么生成的呢？由 Makefile 文件可知，是由 head.s 和 main.c 以及其余各模块的操作系统代码合并来的，可以理解为操作系统的全部核心代码编译后的结果。
 

! This routine checks that the keyboard command queue is empty
! No timeout is used - if this hangs there is something wrong with
! the machine, and we probably couldn't proceed anyway.
empty_8042:
	.word	0x00eb,0x00eb
	in	al,#0x64	! 8042 status port
	test	al,#2		! is input buffer full?
	jnz	empty_8042	! yes - loop
	ret

gdt:
	.word	0,0,0,0		! dummy一个 GDT 描述符占用 8 字节。这里四个 .word，每个 2 字节，总共 8 字节。因为 x86 规定，段选择子的索引为 0 时，表示空选择子，不能指向一个有效的段描述符。所以 GDT 的第一项必须留空

	.word	0x07FF		! 8Mb - limit=2047 (2048*4096=8Mb)这是段界限（Limit）的低 16 位。
	.word	0x0000		! base address=0这是段基址（Base）的低 16 位。
	.word	0x9A00		! code read/exec这一项包含访问权限以及段基址的一部分。
                        ！其中：
                        ！- P = 1：段存在。
                        ！- DPL = 00：特权级 0，即最高特权级。
                        ！- S = 1：普通代码或数据段，而不是系统段。
                        ！- Type = 1010：可执行、可读的代码段。
                        ！所以它代表一个内核级别的、可读的代码段。
	.word	0x00C0		! granularity=4096, 386这里包含两个重要标志：
                        ！- G = 1：段界限采用 4KB 粒度。
                        ！- D = 1：这是 32 位代码段。
                        ！这里要特别理解 G。
                        ！段界限并不是直接表示字节数，而是：实际段界限=0x07FF*4096+4095=0x7FFFFF，因此段长度为：0x800000=8MB
                        ！也就是说，这个代码段允许访问从 0 到 8MB-1 的线性地址范围。

	.word	0x07FF		! 8Mb - limit=2047 (2048*4096=8Mb)
	.word	0x0000		! base address=0
	.word	0x9200		! data read/write
	.word	0x00C0		! granularity=4096, 386

idt_48:
	.word	0			! idt limit=0
	.word	0,0			! idt base=0L

gdt_48:
	.word	0x800		! gdt limit=2048, 256 GDT entries这个标签位置处表示一个 48 位的数据，其中高 32 位存储着的正是全局描述符表 gdt 的内存地址
	.word	512+gdt,0x9	! gdt base = 0X9xxxxgdt 是个标签，表示在本文件内的偏移量，而本文件是 setup.s，编译后是放在 0x90200 这个内存地址的，所以要加上 0x90200 这个值。
	
.text
endtext:
.data
enddata:
.bss
endbss:
