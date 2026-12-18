FROM debian:trixie
ENV LC_ALL=C.UTF-8
RUN apt-get update && apt-get install -y --no-install-recommends \
    live-build debootstrap squashfs-tools xorriso mtools dosfstools ca-certificates cpio \
    build-essential cmake ninja-build pkg-config extra-cmake-modules librsvg2-bin \
    qt6-base-dev qt6-declarative-dev qt6-shadertools-dev qt6-wayland-dev qt6-svg-dev \
    libkf6windowsystem-dev libkf6service-dev kwayland-dev liblayershellqtinterface-dev \
    libkf6archive-dev libkdecorations3-dev imagemagick fonts-inter qt6-svg-plugins \
    qml6-module-qtquick-controls qml6-module-qtquick-dialogs qml6-module-qtquick-effects \
    qml6-module-qtquick-layouts qml6-module-qtquick-shapes qml6-module-qtquick-window \
    qml6-module-qtquick-templates qml6-module-qtcore qml6-module-qt-labs-folderlistmodel \
 && rm -rf /var/lib/apt/lists/*
RUN apt-get update && apt-get install -y --no-install-recommends libkf6globalaccel-dev && rm -rf /var/lib/apt/lists/*
COPY in-container.sh /usr/local/bin/in-container.sh
CMD ["bash", "/usr/local/bin/in-container.sh"]
