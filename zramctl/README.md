
Build Instructions
------------------

Get the source files for util-linux from 

https://github.com/util-linux 

and replace the file sys-utils/zramctl.c with the file zramctl.c from this repository.


Instructions to compile zramctl with the clang19 toolchain on the phone
-----------------------------------------------------------------------

Download, install, and configure the **clang19 toolchain** from the repository https://github.com/bnsmb/clang19_toolchain_for_android on the phone

Download the source files for **util-linux** from the repository https://github.com/util-linux and replace the file **sys-utils/zramctl.c** with the file **zramctl.c** from this repository.

Apply the patches from **Termux** for **util-linux**:  https://github.com/termux/termux-packages/tree/master/packages/util-linux

Create the configure script with 
```
./autogen.sh
```
and execute the script
```
./myconfigure 
```
from this repository to configure the source


Then compile the **zramctl** binary with
```
make zramctl
```
When the make is successfully done, create the final **zramctl** binary using the script
```
./compile_zramctl.sh
```
from this repository

