This is an Android-specific modification of **pik**, originally developed by [jacek-kurlit](https://github.com/jacek-kurlit/pik).

### Modifications

The following changes have been made:

- Replaced [crossterm](https://github.com/crossterm-rs) with the **crossterm** crate from https://github.com/shashankswe2020-ux/rigspark (see http://bnsmb.de/Compiling_programs_for_Android.html#Building_programs_with_TUI_written_in_Rust or details)
- Added a dummy implementation of the `arboard` crate to satisfy the clipboard dependencies. **Clipboard support is therefore not functional in this build.** (see h[ttp://bnsmb.de/Compiling_programs_...ograms_with_CLIPBOARD_support_written_in_RUST for details](http://bnsmb.de/Compiling_programs_for_Android.html#Building_programs_with_CLIPBOARD_support_written_in_RUST))
- Modified process information retrieval to correctly resolve usernames and identify the network ports used by individual processes on Android.
- The default if executed as user **root** is to show all processes (parameter **-o=false**)
- the version string printed if called with the parameter **--version** is **1.0.1-android**

### Screenshots

**pik** executed as user **shell**:

<img width="3210" height="870" alt="image" src="https://github.com/user-attachments/assets/b5c7bbd2-8171-452b-b169-588476494423" />

**pik** executed as user **root**:

<img width="3210" height="986" alt="image" src="https://github.com/user-attachments/assets/4aded5e7-a739-4d1c-9259-05fbbeb54585" />

### Important Notice

**This source code is intended exclusively for Android and cannot be compiled for any other operating system.**

If you want to build **pik** for Linux, macOS, Windows, or another non-Android platform, please download the original source code from:

https://github.com/jacek-kurlit/pik


