This source files in this directory contain a modified `getpwuid` function for Android:

This functions returns `/data/local/tmp/sysroot/home/shell` (*sysroot*) or `/data/local/tmp/home` (*system*) for the home directory if the environment variable **HOME** is not set 
or if the environment variable **HOME** contains "/".

The fallback directory used for **HOME** is the only difference in the enclosed C files:
```
xtrnaw7@t15g /data/develop/git_repos/Tools-for-Android/getpwuid]$ diff my_getpwuid_sysroot.c my_getpwuid_system.c
23c23
<  * - Fallback to /data/local/tmp/sysroot/home/shell
---
>  * - Fallback to /data/local/tmp/home
52c52
<         home_dir = "/data/local/tmp/sysroot/home/shell";
---
>         home_dir = "/data/local/tmp/home";
[xtrnaw7@t15g /data/develop/git_repos/Tools-for-Android/getpwuid]$ 
```

To use the modified function, add the object file to the link command. The original `getpwuid` function is defined in the library `libc.so` - that function will not be used anymore in this case.

