C_OS x86_64 live image

This is a source-built Linux system assembled with Buildroot. It is not an
Arch Linux root filesystem. The live root is held in RAM and is not installed
to disk.

Use `cos help` for network, clock, and optional package commands.
`singularity check` does not need GCC. `singularity build` and `singularity run`
need the optional C_OS toolchain: run `cos install gcc` first.

A small keyboard-driven framebuffer workspace starts on the local screen.
Use the arrow keys and Enter to browse Home, Ran, Wi-Fi, System, and Console;
press Q or choose Console to reach the shell. The serial console stays plain.
This is not a full desktop: there is no window manager, mouse, X11, or Wayland.
If no usable framebuffer is available, use the text console instead.
