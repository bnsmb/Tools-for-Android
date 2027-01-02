clang -c $CFLAGS  -fPIE -o android_env_wrapper.o android_env_wrapper.c
if [ $? -eq 0 ] ; then
  ls -l android_env_wrapper.o
fi
