export PATH="/opt/ran-sdk/bin:$PATH"
export PAGER=less

if [[ -t 1 ]]; then
    printf '\n\033[1;35mC_OS\033[0m · Arch Linux · '
    /opt/ran-sdk/bin/singularity --version
    printf '\n'
    printf 'Commands: ran, nmtui, cos-gfx, sudo pacman ...\n'
    printf 'Graphics are optional; run cos-gfx from this console.\n\n'
fi
