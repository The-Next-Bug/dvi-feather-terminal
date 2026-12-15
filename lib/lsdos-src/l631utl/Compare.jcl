.
.Binary compare of assembled LS-DOS 6.3.1 files with
.the originals as downloaded from Tim Mann's site.
.
.  Disk L631BIN  goes in drive :3
.  Disk LD4-631  goes in drive :2
.  Disk L631UTL  goes in drive :1
.
.This JCL file pauses after every compare so you can see that the files
.are the same.  BOOT/SYS and LOWCORE/CIM will have different lengths.
.
//pause Press ENTER when ready
.
comp boot/sys.system6:2 lowcore/cim:3
//pause
comp sys0/sys.system6:2 sys0/cmd:3
//pause
comp sys1/sys.system6:2 sys1/cmd:3
//pause
comp sys2/sys.system6:2 sys2/cmd:3
//pause
comp sys3/sys.system6:2 sys3/cmd:3
//pause
comp sys4/sys.system6:2 sys4/cmd:3
//pause
comp sys5/sys.system6:2 sys5/cmd:3
//pause
comp sys6/sys.system6:2 sys6/cmd:3
//pause
comp sys7/sys.system6:2 sys7/cmd:3
//pause
comp sys8/sys.system6:2 sys8/cmd:3
//pause
comp sys9/sys.system6:2 sys9/cmd:3
//pause
comp sys10/sys.system6:2 sys10/cmd:3
//pause
comp sys11/sys.system6:2 sys11/cmd:3
//pause
comp sys12/sys.system6:2 sys12/cmd:3
//pause
comp sys13/sys.system6:2 sys13/cmd:3
//pause
comp backup/cmd.utility:2 backup/cmd:3
//pause
comp comm/cmd.utility:2 comm/cmd:3
//pause
comp conv/cmd.utility:2 conv/cmd:3
//pause
comp dateconv/cmd.utility:2 dateconv/cmd:3
//pause
comp diskcopy/cmd.utility:2 diskcopy/cmd:3
//pause
comp format/cmd.utility:2 format/cmd:3
//pause
comp help/cmd.utility:2 help/cmd:3
//pause
comp log/cmd.utility:2 log/cmd:3
//pause
comp patch/cmd.utility:2 patch/cmd:3
//pause
comp repair/cmd.utility:2 repair/cmd:3
//pause
comp tape100/cmd.utility:2 tape100/cmd:3
//pause
comp click/flt.filter:2 click/flt:3
//pause
comp com/dvr.driver:2 com/dvr:3
//pause
comp floppy/dct.driver:2 floppy/dct:3
//pause
comp forms/flt.filter:2 forms/flt:3
//pause
comp ksm/flt.filter:2 ksm/flt:3
//pause
comp memdisk/dct.driver:2 memdisk/dct:3
.
. Finished comparing assembled and original files.
.
//exit
