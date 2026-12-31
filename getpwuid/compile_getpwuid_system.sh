set -x

gcc -c my_getpwuid_system.c -o my_getpwuid_system.o
ar rcs libmyuid_system.a my_getpwuid_system.o
