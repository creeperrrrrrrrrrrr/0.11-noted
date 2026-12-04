;*******************************************************************
;*功能：boot目录为系统引导汇编程序
;*******************************************************************/

;*******************************************************************
;*功能：这些地址符号后面可以选择一个叹号：!。如果加上，表明先根据寻址
;*规则修改寄存器，然后根据寄存器中的值访问内存；如果不加叹号，表示直接
;*根据寻址规则访问内存。
;******************************************************************/
!
! SYS_SIZE is the number of clicks (16 bytes) to be loaded.
! 0x3000 is 0x30000 bytes = 196kB, more than enough for current
! versions of linux
!
SYSSIZE = 0x3000
!
!	bootsect.s		(C) 1991 Linus Torvalds
!
! bootsect.s is loaded at 0x7c00 by the bios-startup routines, and moves
! iself out of the way to address 0x90000, and jumps there.
!
! It then loads 'setup' directly after itself (0x90200), and the system
! at 0x10000, using BIOS interrupts. 
!
! NOTE! currently system is at most 8*65536 bytes long. This should be no
! problem, even in the future. I want to keep it simple. This 512 kB
! kernel size should be enough, especially as this doesn't contain the
! buffer cache as in minix
!
! The loader has been made as simple as possible, and continuos
! read errors will result in a unbreakable loop. Reboot by hand. It
! loads pretty fast by getting whole sectors at a time whenever possible.

.globl begtext, begdata, begbss, endtext, enddata, endbss！定义了边界，代码段数据段和bss段的开始和结束，globl表示把这些符号声明为全局符号，使链接器等其他模块也可以看到
.text
begtext:
.data
begdata:
.bss
begbss:
.text

SETUPLEN = 4				! nr of setup-sectors   setup占四个扇区
BOOTSEG  = 0x07c0			! original address of boot-sector！第一扇区位置，bios把启动区512字节搬运至此
INITSEG  = 0x9000			! we move boot here - out of the way 	setup 所在的段地址
SETUPSEG = 0x9020			! setup starts here	system setup 所在的段地址
SYSSEG   = 0x1000			! system loaded at 0x10000 (65536).	system 加载的段地址
ENDSEG   = SYSSEG + SYSSIZE		! where to stop loadingsystem 加载结束位置

! ROOT_DEV:	0x000 - same type of floppy as boot.
!		0x301 - first partition on first drive etc
ROOT_DEV = 0x306

entry _start
_start:
	mov	ax,#BOOTSEG  ！mov就是将后面的值复制到前面的地址
	mov	ds,ax        ！ds是段基址寄存器，数据段寄存器，之后的地址都是偏移地址，ox7c0，这里的基址要左移四位，是一个历史遗留问题，为了在十六位的实模式下寻访到二十位的地址
	mov	ax,#INITSEG
	mov	es,ax    ！附加段，0x9000，扩展段寄存器
	mov	cx,#256   ！cx是计数段寄存器
	sub	si,si ！源变址source index
	sub	di,di ！目的变址，sub a b结果是a=a-b destination index
	rep      ！重复执行，执行次数就是counting寄存器里的值
	movw   ！复制一个字，次数是cx寄存器内的值，256x2字节就是512字节
	jmpi	go,INITSEG ！跳转到0x9000：go执行，这个操作之后ip变成了go，cs（代码段寄存器）变成了0x9000
go:	mov	ax,cs ！cs是代码段寄存器，ip是指令指针，jmp go 是当前代码段里跳到另一个位置，go后的代码在哪里，go就是哪行的偏移地址标签
	mov	ds,ax  ！segment是段寄存器的缩写，code代码，date数据，stack堆栈，extra附加
	mov	es,ax
! put stack at 0x9ff00.
	mov	ss,ax           ！ss是栈段寄存器，后续配合栈基址（栈指针）寄存器sp表示此时的栈顶地址
	mov	sp,#0xFF00		! arbitrary value >>512，栈顶地址是ss：sp指向的0x9ff00处，sp stack pointer 堆栈指针寄存器bp base pointer基指针寄存器
！在这里把cs，ds，ss和sp都设置好了
! load the setup-sectors directly after the bootblock.
! Note that 'es' is already set up.

load_setup:
	mov	dx,#0x0000		! drive 0, head 0
	mov	cx,#0x0002		! sector 2, track 0 counting计数寄存器
	mov	bx,#0x0200		! address = 512, in INITSEG base基地址寄存器
	mov	ax,#0x0200+SETUPLEN	! service 2, nr of sectors ax是累加寄存器，accumulator
	int	0x13			! read it
	jnc	ok_load_setup		! ok - continue将硬盘的第 2 个扇区开始，把数据加载到内存 0x90200 处，共加载 4 个扇区
	mov	dx,#0x0000
	mov	ax,#0x0000		! reset the diskette
	int	0x13  ！发起十三号中断，读取磁盘相关功能，硬盘第二个扇区开始数据加载到0x90200，共四个扇区
	j	load_setup

ok_load_setup:

! Get disk drive parameters, specifically nr of sectors/track把从硬盘第 6 个扇区开始往后的 240 个扇区，加载到内存 0x10000 处

	mov	dl,#0x00
	mov	ax,#0x0800		! AH=8 is get drive parameters
	int	0x13
	mov	ch,#0x00
	seg cs
	mov	sectors,cx
	mov	ax,#INITSEG
	mov	es,ax

! Print some inane message

	mov	ah,#0x03		! read cursor pos
	xor	bh,bh
	int	0x10
	
	mov	cx,#24
	mov	bx,#0x0007		! page 0, attribute 7 (normal)
	mov	bp,#msg1
	mov	ax,#0x1301		! write string, move cursor
	int	0x10

! ok, we've written the message, now
! we want to load the system (at 0x10000)

	mov	ax,#SYSSEG
	mov	es,ax		! segment of 0x010000
	call	read_it
	call	kill_motor

! After that we check which root-device to use. If the device is
! defined (!= 0), nothing is done and the given device is used.
! Otherwise, either /dev/PS0 (2,28) or /dev/at0 (2,8), depending
! on the number of sectors that the BIOS reports currently.

	seg cs
	mov	ax,root_dev
	cmp	ax,#0
	jne	root_defined
	seg cs
	mov	bx,sectors
	mov	ax,#0x0208		! /dev/ps0 - 1.2Mb
	cmp	bx,#15
	je	root_defined
	mov	ax,#0x021c		! /dev/PS0 - 1.44Mb
	cmp	bx,#18
	je	root_defined
undef_root:
	jmp undef_root
root_defined:
	seg cs
	mov	root_dev,ax

! after that (everyting loaded), we jump to
! the setup-routine loaded directly after
! the bootblock:

	jmpi	0,SETUPSEG    !在这里跳转setup，从okloadsetup到这里是把从硬盘第 6 个扇区开始往后的 240 个扇区，加载到内存 0x10000 处，这些是除开boot和setup之外的代码

! This routine loads the system at address 0x10000, making sure
! no 64kB boundaries are crossed. We try to load it as fast as
! possible, loading whole tracks whenever we can.
!
! in:	es - starting address segment (normally 0x1000)
!
sread:	.word 1+SETUPLEN	! sectors read of current track
head:	.word 0			! current head
track:	.word 0			! current track

read_it:
	mov ax,es
	test ax,#0x0fff
die:	jne die			! es must be at 64kB boundary
	xor bx,bx		! bx is starting address within segment
rp_read:
	mov ax,es
	cmp ax,#ENDSEG		! have we loaded all yet?
	jb ok1_read
	ret
ok1_read:
	seg cs
	mov ax,sectors
	sub ax,sread
	mov cx,ax
	shl cx,#9
	add cx,bx
	jnc ok2_read
	je ok2_read
	xor ax,ax
	sub ax,bx
	shr ax,#9
ok2_read:
	call read_track
	mov cx,ax
	add ax,sread
	seg cs
	cmp ax,sectors
	jne ok3_read
	mov ax,#1
	sub ax,head
	jne ok4_read
	inc track
ok4_read:
	mov head,ax
	xor ax,ax
ok3_read:
	mov sread,ax
	shl cx,#9
	add bx,cx
	jnc rp_read
	mov ax,es
	add ax,#0x1000
	mov es,ax
	xor bx,bx
	jmp rp_read

read_track:
	push ax
	push bx
	push cx
	push dx
	mov dx,track
	mov cx,sread
	inc cx
	mov ch,dl
	mov dx,head
	mov dh,dl
	mov dl,#0
	and dx,#0x0100
	mov ah,#2
	int 0x13
	jc bad_rt
	pop dx
	pop cx
	pop bx
	pop ax
	ret
bad_rt:	mov ax,#0
	mov dx,#0
	int 0x13
	pop dx
	pop cx
	pop bx
	pop ax
	jmp read_track

!/*
! * This procedure turns off the floppy drive motor, so
! * that we enter the kernel in a known state, and
! * don't have to worry about it later.
! */
kill_motor:
	push dx
	mov dx,#0x3f2
	mov al,#0
	outb
	pop dx
	ret

sectors:
	.word 0

msg1:
	.byte 13,10
	.ascii "Loading system ..."
	.byte 13,10,13,10

.org 508
root_dev:
	.word ROOT_DEV
boot_flag:
	.word 0xAA55

.text
endtext:
.data
enddata:
.bss
endbss:
