# The image GstPipeStudio is built and checked in (docker/build.sh).
#   BASE=ubuntu:22.04 (default), ubuntu:24.04, or nvcr.io/nvidia/deepstream:<tag> for the tests that need NVIDIA's elements
ARG BASE=ubuntu:22.04
FROM ${BASE}

ENV DEBIAN_FRONTEND=noninteractive \
    LANG=C.UTF-8 \
    QT_HOME=/opt/Qt

# A base image may bring an older CMake in /usr/local (DeepStream has 3.15); it would hide the one apt installs.
RUN rm -rf /usr/local/bin/cmake /usr/local/bin/ctest /usr/local/bin/cpack /usr/local/bin/ccmake /usr/local/share/cmake-*

COPY scripts/setup/gstreamer.sh scripts/setup/qt.sh scripts/setup/build_tools.sh /setup/

# Qt is built with at most QT_JOBS compilers at once, so that the build fits in the memory of a desktop computer.
ARG QT_JOBS=8
RUN /setup/gstreamer.sh && \
    taskset -c "0-$((QT_JOBS - 1))" /setup/qt.sh && \
    /setup/build_tools.sh && \
    rm -rf /var/lib/apt/lists/*

# The lint tools in a layer of their own, after Qt: changing them does not build Qt again.
COPY scripts/setup/lint_tools.sh /setup/
RUN /setup/lint_tools.sh && rm -rf /var/lib/apt/lists/*

# Qt is not in /root, so that the container can run as your own user and leave build files that are yours.
ENV CMAKE_PREFIX_PATH=/opt/Qt/6.8.3 \
    PATH=/opt/Qt/6.8.3/bin:${PATH}

WORKDIR /workspace
CMD ["/bin/bash"]
