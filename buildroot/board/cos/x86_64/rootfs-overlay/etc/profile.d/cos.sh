# Keep user-installed C_OS toolchains ahead of the system PATH.
case ":${PATH:-}:" in
    *":$HOME/.local/bin:"*) ;;
    *) PATH="$HOME/.local/bin${PATH:+:$PATH}" ;;
esac
export PATH

# Keep interactive console sessions easy to identify.
PS1='C_OS> '
export PS1

# Start the small framebuffer workspace only on the local graphical VT.
# Serial consoles retain a plain shell for headless use and automated tests.
if [ -n "${PS1:-}" ] && [ "${C_OS_GUI_AUTOSTART:-1}" = 1 ] && [ -x /usr/bin/c-os-gui ]; then
    current_tty=$(tty 2>/dev/null || :)
    if [ "$current_tty" = /dev/tty1 ] && [ -z "${C_OS_GUI_STARTED:-}" ]; then
        C_OS_GUI_STARTED=1
        export C_OS_GUI_STARTED
        /usr/bin/c-os-gui
    fi
fi
