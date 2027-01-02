set -x

clang -fPIE -pie -Wno-implicit-function-declaration -Wno-int-conversion $CFLAGS -o test_env_wrapper test_env_wrapper.c  android_env_wrapper.o $LDFLAGS
if [ $? -eq 0 ] ; then
   ls -l test_env_wrapper
fi

