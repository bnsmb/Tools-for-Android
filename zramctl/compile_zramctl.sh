/data/local/tmp/sysroot/usr/clang19/bin/clang \
-fsigned-char \
-fno-common \
-Wall \
-Wextra \
-Waddress-of-packed-member \
-Wembedded-directive \
-Wextra-semi \
-Wformat-security \
-Wimplicit-function-declaration \
-Wmissing-declarations \
-Wmissing-prototypes \
-Wnested-externs \
-Wno-missing-field-initializers \
-Wold-style-definition \
-Wpointer-arith \
-Wredundant-decls \
-Wsign-compare \
-Wstrict-prototypes \
-Wtype-limits \
-Wuninitialized \
-Wunused-but-set-parameter \
-Wunused-but-set-variable \
-Wunused-parameter \
-Wunused-result \
-Wunused-variable \
-Wvla \
-Walloca \
-Werror=sequence-point \
-I./libsmartcols/src \
-I/data/local/tmp/sysroot/usr/include \
-I/data/local/tmp/sysroot/usr/clang19/include \
-I/data/local/tmp/sysroot/usr/ndk/r27d/include \
-I/data/local/tmp/sysroot/usr/ndk/r27d/sysroot/usr/include/aarch64-linux-android \
-I/data/local/tmp/sysroot/usr/ndk/r27d/sysroot/usr/include \
-I/data/local/tmp/develop/sysroot/usr/include \
--sysroot=/data/local/tmp/sysroot/usr/ndk/r27d/sysroot \
-B/data/local/tmp/sysroot/usr/ndk/r27d/sysroot/usr/lib/aarch64-linux-android/31/ \
--sysroot=/data/local/tmp/sysroot/usr/ndk/r27d/sysroot \
-o zramctl \
sys-utils/zramctl-zramctl.o \
lib/zramctl-ismounted.o \
 \
-L/data/local/tmp/sysroot/usr/lib \
-L/data/local/tmp/sysroot/usr/ndk/r27d/sysroot/usr/lib/aarch64-linux-android/31 \
-L/data/local/tmp/sysroot/usr/ndk/r27d/sysroot/usr/lib/aarch64-linux-android \
-L/data/local/tmp/develop/sysroot/usr/lib \
./.libs/libcommon.a \
./.libs/libsmartcols.a \
/data/local/tmp/sysroot/usr/lib/libintl.a \
/data/local/tmp/develop/sysroot/usr/lib/libiconv.a \
-lc \

if [ $? -eq 0  ];then
  ls zramctl
  myldd zramctl
fi

