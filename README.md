# Tools-for-Android
This repository contains the source code for tools I've developed for Android and also some additional source files for Unix tools that I compiled for Android


| Tool | OS | Description | 
| ---| ---| ---| 
| android_env_wrapper | Android | an object file to set default values for specific environment variables <br>this is work in progress
| avc2inject | Android | a simple program to convert **avc: denied** messages for SELinux violations<br> to **magisk** or **inject-policy** commands <br> see http://bnsmb.de/My_HowTos_for_Android.html#How_to_add_SELinux_policies_to_the_running_Android_OS |
| getpwuid | Android | a getpwuid version that returns a writable directory<br> as home directory of a user |
| load_policy | Android | a simple program to load SELinux rules<br> see http://bnsmb.de/My_HowTos_for_Android.html#How_to_add_SELinux_policies_to_the_running_Android_OS <br>**Note:** use only if there is no load_policy executable in the installed Android OS |
| pik | Android | source code for pik from<br>https://github.com/jacek-kurlit/pik <br>modified for Android |
| tmux | Android | additional source file for tmux <br> see the the comments in the file
| usbreset | Linux | simple program to reset the USB port used to connect to an Android phone <br> see http://bnsmb.de/My_HowTos_for_Android.html#How_to_reset_the_USB_port_used_to_connect_an_Android_phone |
| zramctl | Android | **zramctl** for Android <br> see http://bnsmb.de/My_HowTos_for_Android.html#How_to_use_a_compressed_zram_device_as_swap_device_in_Android |

**Notes**

Compiled binaries for Android on **arm64** CPUs are in the directory <a href="./bin/android">./bin/android</a>; compiled binaries for Linux on **x86_64** CPUs are in the directory  <a href="./bin/linux">./bin/linux</a>.

The source code for the binary **mount_dynamic_partitions** (see [here](http://bnsmb.de/My_HowTos_for_Android.html#How_to_access_the_system_partition_while_the_phone_is_booted_into_the_LineageOS_recovery_-_2_-)) is in the repository https://github.com/bnsmb/parse-android-dynparts-for-Android

Other binaries for Android on **arm64** CPUs are in this GitHub repository:

https://github.com/bnsmb/binaries-for-Android
