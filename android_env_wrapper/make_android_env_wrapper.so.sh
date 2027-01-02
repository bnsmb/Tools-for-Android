$CC -fPIC -shared -o libandroid_env_wrapper.so android_env_wrapper.c

if [ $? -eq 0 ] ; then
  ls -l libandroid_env_wrapper.so
  file libandroid_env_wrapper.so
fi

