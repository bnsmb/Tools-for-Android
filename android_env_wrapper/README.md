
# android_env_wrapper.c – a wrapper function for executables that sets default values for environment variables

**android_env_wrapper.c** contains code to set default values for a fixed set of environment variables by calling `setenv()` from a constructor function. 

The constructor run automatically before `main()`, so the defaults are in place when the program starts. No changes to the target program's source code are
needed - just link the object file **android_env_wrapper.o**.


**Example:**

```
$CC ./android_env_wrapper.o <other object files, libaries, and switches to link the executabl\> ...
```

See <a href="#environment_variables">below</a> for list of environment variables supported by **android_env_wrapper.c**. 

See the source code in the file <a href="./android_env_wrapper.c">android_env_wrapper.c</a> for instructions to add other environment 
variables to the code.

To test the function in **android_env_wrapper.c** set the environment variable `VERBOSE` to a non-empty value before starting the executable -- the 
function then prints debug messages to STDERR -- example:

```
[shell@localhost /data/local/tmp/develop/src_for_testing/vim-9.2.1588]$ for i in HOME TERMINFO TERM SSL_CERT_FILE  VIMRUNTIME ; do echo "$i is curently \"$( eval echo \$$i )\"" ; done
HOME is curently ""
TERMINFO is curently ""
TERM is curently ""
SSL_CERT_FILE is curently "/data/local/tmp/sysroot/etc/security/ca-certificates.crt"
VIMRUNTIME is curently ""
[shell@localhost /data/local/tmp/develop/src_for_testing/vim-9.2.1588]$ 

[shell@localhost /data/local/tmp/develop/src_for_testing/vim-9.2.1588]$ VERBOSE=0 ./src/vim --version >/dev/null                                                                       
VLOG: HOME=/data/local/tmp/sysroot/home/shell (default, directory exists)
VLOG: TERM=xterm-256color (default, TERM not set)
VLOG: TERMINFO=/data/local/tmp/sysroot/etc/terminfo (default, directory exists)
VLOG: TMUX_TMPDIR=/data/local/tmp (from TMPDIR/TMP)
VLOG: SSL_CERT_FILE=/data/local/tmp/sysroot/etc/security/ca-certificates.crt (already set, kept)
VLOG: VIMRUNTIME=/data/local/tmp/sysroot/usr/share/vim (default, directory exists)
[shell@localhost /data/local/tmp/develop/src_for_testing/vim-9.2.1588]$ 
```


To test the functionality, the executable **test_env_wrapper** can be used

**Examples:**

```
[shell@localhost /data/local/tmp/develop/src_for_testing/vim-9.2.1588]$ /data/local/tmp/develop/test_env_wrapper 
=== android_env_wrapper test (constructor version) ===
VERBOSE=(unset)
ANDROID_ENV_WRAPPER_DISABLE=(unset)

HOME             = /data/local/tmp/sysroot/home/shell
TERM             = xterm-256color
TERMINFO         = /data/local/tmp/sysroot/etc/terminfo
TMUX_TMPDIR      = /data/local/tmp
SSL_CERT_FILE    = /data/local/tmp/sysroot/etc/security/ca-certificates.crt
VIMRUNTIME       = /data/local/tmp/sysroot/usr/share/vim
[shell@localhost /data/local/tmp/develop/src_for_testing/vim-9.2.1588]$ 
```

```
[shell@localhost /data/local/tmp/develop/src_for_testing/vim-9.2.1588]$ /data/local/tmp/develop/test_env_wrapper HOME
=== android_env_wrapper test (constructor version) ===
VERBOSE=(unset)
ANDROID_ENV_WRAPPER_DISABLE=(unset)

HOME             = /data/local/tmp/sysroot/home/shell
[shell@localhost /data/local/tmp/develop/src_for_testing/vim-9.2.1588]$ 
```


To disable the new functionality, set the environment variable `ANDROID_ENV_WRAPPER_DISABLE` to **1** before starting the executable.

----

## Build instructions

The script <a href="./make_android_env_wrapper.o.sh">make_android_env_wrapper.o.sh</a> can be used to compile the object file.

The script <a href="./make_test_env_wrapper.c.sh">make_test_env_wrapper.c.sh</a> can be used to compile the test executable

The script <a href="./make_android_env_wrapper.so.sh">make_android_env_wrapper.so.sh</a> can be used to compile the dynamic library (*.so)

----

## Supported environment variables
<a name="environment_variables"></a>

Currently these environment variables are set in **android_env_wrapper.c**:

### HOME

If the environment variable `HOME` is not set or is set to “/”, `HOME` is set to **/data/local/tmp/sysroot/home/\<username\>**.
if this directory does not exist, **/data/local/tmp** is used.


### TERMINFO

If the environment variable `TERMINFO` is unset or empty, the terminfo database is searched in this order:

    /data/local/tmp/usr/share/terminfo
    /data/local/tmp/sysroot/etc/terminfo
    /system/etc/terminfo
    /system_ext/etc/terminfo
    /product/etc/terminfo


### TERM

If the environment variable `TERMINFO` is unset or empty,, `TERM` is set to **xterm-256color**.


### SSL_CERT_FILE

If the environment variable `SSL_CERT_FILE` is not set, the certificate bundle file is searched in this order:

    ./ca-certificates.crt
    $HOME/ca-certificates.crt
    /etc/security/ca-certificates.crt
    /data/local/tmp/sysroot/etc/security/ca-certificates.crt


### TMUX_TMPDIR

If the environment variable `TMUX_TMPDIR` is unset or empty, the function tries to determine a usable directory in this order:

    TMPDIR (if set, non-empty, exists, and a Unix-domain socket can be created in it)
    TMP (same checks as TMPDIR)
    First usable directory from this list:
        /tmp
        /data/local/tmp/sysroot/var/tmp
        /data/local/tmp

A candidate is only accepted if a Unix-domain socket can actually be created and removed inside it (via bind() + unlink()). 
This matches what tmux requires at runtime. Directories where the current user cannot create a socket are skipped.

**Note:** This environment variable is used exclusively by **tmux** and is provided here solely as an example.


### VIMRUNTIME

If the environment variable `VIMRUNTIME` is unset or empty, the function tries to determine a usable directory in this order:

	./vim
	$HOME/vim
	/data/local/tmp/sysroot/usr/share/vim
	/system/usr/share/vim
	/system_ext/usr/share/vim
	/product/usr/share/vim

**Note:** This environment variable is used exclusively by **vim** and is provided here solely as an example.

----

## Using the constructor for an existing executable

To use the constructor with an existing executable file without relinking it, you can use Android's preload feature.

**Example:**
```
[shell@localhost /]$ VERBOSE=0 LD_PRELOAD=/data/local/tmp/libandroid_env_wrapper.so  /system_ext/bin/vim --version >/dev/null
VLOG: HOME=/data/local/tmp/sysroot/home/shell (default, directory exists)
VLOG: TERM=xterm-256color (default, TERM not set)
VLOG: TERMINFO=/data/local/tmp/sysroot/etc/terminfo (default, directory exists)
VLOG: TMUX_TMPDIR=/data/local/tmp (from TMPDIR/TMP)
VLOG: SSL_CERT_FILE=/data/local/tmp/sysroot/etc/security/ca-certificates.crt (already set, kept)
VLOG: VIMRUNTIME=/data/local/tmp/sysroot/usr/share/vim (default, directory exists)
[shell@localhost /]$ 
```

In this case, however, you can also use a shell script to set the environment variables before running the executable file …

----

Another way to use the constructor for an existing executable file is to add the library with the constructor to the list of libraries required by the binary file:

```
ASUS_I006D:/data/local/tmp $  patchelf --add-needed  libandroid_env_wrapper.so ./vim
ASUS_I006D:/data/local/tmp $

ASUS_I006D:/data/local/tmp $ myldd ./vim

# Executing ldd "/data/local/tmp/./vim"
   linux-vdso.so.1 => [vdso] (0x7d4e94a000)
CANNOT LINK EXECUTABLE "linker64": library "libandroid_env_wrapper.so" not found: needed by main executable

Libraries required by "/data/local/tmp/./vim" are:
 libandroid_env_wrapper.so
 libselinux.so
 libncurses.so
 libm.so
 libc++.so
 libc.so
 libdl.so
ASUS_I006D:/data/local/tmp $

ASUS_I006D:/data/local/tmp $  ./vim
CANNOT LINK EXECUTABLE "./vim": library "libandroid_env_wrapper.so" not found: needed by main executable
1|ASUS_I006D:/data/local/tmp $

ASUS_I006D:/data/local/tmp $ LD_LIBRARY_PATH=$PWD VERBOSE=0 ./vim --version >/dev/null                                                                                     
VLOG: HOME=/ (already set, kept)
VLOG: TERM=xterm-256color (already set, kept)
VLOG: TERMINFO=/system_ext/etc/terminfo (already set, kept)
VLOG: TMUX_TMPDIR=/data/local/tmp (from TMPDIR/TMP)
VLOG: SSL_CERT_FILE=/etc/security/ca-certificates.crt (default, file exists)
VLOG: VIMRUNTIME=/data/local/tmp/sysroot/usr/share/vim (default, directory exists)
ASUS_I006D:/data/local/tmp $
```

A **patchelf** binary for **arm64** CPUs is available here: https://bnsmb.de/files/public/Android/binaries_for_arm64/patchelf-0.19.1


----

**Note**

In the directory <a href="./v1.00">./v1.00</a> is my first attempt to solve the “problem”—the source file in that directory replaces the libc function `getenv` to implement the default values. In principle, this works; however, many programs also use other methods to read the environment, and then the program receives different values for the environment variables.

----

