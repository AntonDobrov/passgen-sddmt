FROM mcr.microsoft.com/devcontainers/base:noble

USER root

ENV LANG=C.UTF-8 \
    LC_ALL=C.UTF-8

# Shared build dependencies
COPY build-deps.txt /tmp/passgen-build-deps.txt

# Extra tools are only required for interactive development
RUN apt-get update \
    && DEBIAN_FRONTEND=noninteractive xargs -a /tmp/passgen-build-deps.txt \
        apt-get install -y --no-install-recommends \
        gdb ninja-build clang-format \
    && rm -rf /var/lib/apt/lists/* /tmp/passgen-build-deps.txt

# Preserve interactive Bash history across container rebuilds
RUN install -d -o vscode -g vscode /commandhistory \
    && printf '\n# Passgen persistent shell history\nexport HISTFILE=/commandhistory/.bash_history\nshopt -s histappend\n' \
        >> /home/vscode/.bashrc

USER vscode
