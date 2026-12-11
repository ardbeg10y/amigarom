#!/usr/bin/env bash
# Tested on Ubuntu 26.04 WSL. Run explicitly as root.
set -euo pipefail
[[ "$(id -u)" == 0 ]] || { echo 'Root is required for apt installation.' >&2; exit 1; }
export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y build-essential gcc-multilib g++-multilib autoconf automake \
    libtool bison flex gawk texinfo wget curl unzip xz-utils libgmp-dev \
    libmpfr-dev libmpc-dev libisl-dev libncurses-dev zlib1g-dev libpng-dev \
    pkg-config gettext gperf libxml2-utils python3 python3-mako cmake meson \
    ninja-build netpbm lhasa genisoimage fs-uae xvfb xdotool x11-utils \
    x11-apps xauth imagemagick ripgrep unadf
