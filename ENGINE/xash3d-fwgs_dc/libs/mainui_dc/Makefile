TARGET = libmenu.a
DEFINES = -D_KOS_=1 -D_SH4_=1 -DXASH_GAMEDIR=\"valve\" -DXASH_LOW_MEMORY=2 -DSTDINT_H=<stdint.h> -DHAVE_TGMATH_H=0 -DXASH_STATIC_LIBS=1
INCLUDES = -I../../public -I../../common -I../../engine -I../../engine/common -I../../pm_shared
KOS_CFLAGS += $(INCLUDES) $(DEFINES) -Os -fno-omit-frame-pointer -ffunction-sections -Wno-implicit-function-declaration
OBJS = menu_dc.o
include ../../Makefile.library
