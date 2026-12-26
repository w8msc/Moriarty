# The system the Linux packages are built on: old enough that the result also runs on newer ones.
# Qt's own ARM build needs glibc 2.38, so for ARM use --build-arg BASE=ubuntu:24.04.
ARG BASE=ubuntu:22.04
FROM ${BASE}
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
    cmake g++ make file patchelf binutils ca-certificates squashfs-tools desktop-file-utils xvfb \
    libgl-dev libegl-dev libopengl-dev libvulkan-dev libfontconfig1 libfreetype6 libdbus-1-3 libglib2.0-0 \
    libxkbcommon-dev libxkbcommon-x11-0 libx11-xcb1 libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 \
    libxcb-randr0 libxcb-render-util0 libxcb-shape0 libxcb-xinerama0 libxcb-xkb1 libxcb-sync1 libxcb-xfixes0 \
    libwayland-client0 libwayland-cursor0 libwayland-egl1 libgtk-3-0 libudev1 fonts-dejavu-core
