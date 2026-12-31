set -x

gcc -c my_getpwuid_sysroot.c -o my_getpwuid_sysroot.o
ar rcs libmyuid_sysroot.a my_getpwuid_sysroot.o
