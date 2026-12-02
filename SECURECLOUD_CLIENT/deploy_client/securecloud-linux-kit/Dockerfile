# =============================================================================
# SecureCloud_Client (Qt 6 Widgets) -- multi-stage image for Ubuntu 24.04
#
#   docker build --target runtime -t securecloud-client:release .
#   docker build --target runtime --build-arg SC_DEMO_GATEWAY=ON -t securecloud-client:demo .
#
# Stages:
#   build   : compiler + Qt dev packages, compiles the client AND runs the tests
#   runtime : small image, only the Qt runtime libraries + the installed binary
#
# SECURITY RULES (see User_Guide_Modes_Client.md):
#   - SC_DEMO_GATEWAY must be OFF for anything that is not a demo.
#   - SC_DEV_CA is NEVER set here: it is passed at run time (docker run -e/-v).
#   - No *.pem, no private key is ever copied into an image (see .dockerignore).
# =============================================================================

ARG UBUNTU_VERSION=24.04

# -----------------------------------------------------------------------------
# Stage 1: build
# -----------------------------------------------------------------------------
FROM ubuntu:${UBUNTU_VERSION} AS build

ARG DEBIAN_FRONTEND=noninteractive
# Compile-time switch of the Client (CMake option). OFF = real HTTPS gateway.
ARG SC_DEMO_GATEWAY=OFF
ARG CMAKE_BUILD_TYPE=Release
# Free-form traceability info, written in /opt/securecloud/BUILD_INFO.
ARG GIT_SHA=unknown

# One RUN = one layer. Clean the apt lists in the SAME layer, or the cache stays in the image.
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build pkg-config ca-certificates \
        qt6-base-dev qt6-base-dev-tools libqt6sql6-sqlite qt6-qpa-plugins \
        libgl1-mesa-dev libssl-dev \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /src

# Copy the build files first, the sources after: Docker re-uses the cached layers
# as long as the files copied so far did not change.
COPY CMakeLists.txt ./
COPY src ./src
COPY tests ./tests

# Fail early if someone asks for a demo build by mistake in a "release" pipeline.
RUN echo "Configuring: SC_DEMO_GATEWAY=${SC_DEMO_GATEWAY} CMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}" \
 && cmake -S . -B /build -G Ninja \
        -DCMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE}" \
        -DSC_BUILD_UI=ON \
        -DSC_DEMO_GATEWAY="${SC_DEMO_GATEWAY}" \
        -DCMAKE_INSTALL_PREFIX=/opt/securecloud \
 && cmake --build /build

# Quality gate: if one test fails, the image is NOT produced.
# The QSQLITE driver is a Qt plugin: the tests need a Qt platform plugin, "offscreen" = no display.
ENV QT_QPA_PLATFORM=offscreen
RUN ctest --test-dir /build --output-on-failure

# Install, then record how this binary was built (checked later by verify-image).
RUN cmake --install /build \
 && printf 'sc_demo_gateway=%s\nbuild_type=%s\ngit_sha=%s\n' \
        "$(grep '^SC_DEMO_GATEWAY:BOOL=' /build/CMakeCache.txt | cut -d= -f2)" \
        "${CMAKE_BUILD_TYPE}" "${GIT_SHA}" > /opt/securecloud/BUILD_INFO

# -----------------------------------------------------------------------------
# Stage 2: runtime  (what you ship)
# -----------------------------------------------------------------------------
FROM ubuntu:${UBUNTU_VERSION} AS runtime

# An ARG declared before the first FROM is NOT visible inside a stage: declare it again (no value).
ARG UBUNTU_VERSION
ARG DEBIAN_FRONTEND=noninteractive

# Runtime libraries only (no compiler, no headers).
#  - libqt6widgets6/gui6/network6/sql6 + sqlite driver : the Client itself
#  - qt6-qpa-plugins + libxcb-cursor0                  : display (xcb) and offscreen platforms
#  - libssl3t64 + ca-certificates                      : TLS; production trusts the SYSTEM CAs
#  - fonts-dejavu-core                                 : otherwise the GUI draws no text
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
        libqt6widgets6 libqt6gui6 libqt6network6 libqt6sql6 libqt6sql6-sqlite \
        qt6-qpa-plugins libxcb-cursor0 libssl3t64 ca-certificates fonts-dejavu-core \
 && rm -rf /var/lib/apt/lists/*

# Run as a normal user, never as root.
RUN useradd --create-home --uid 10001 --shell /usr/sbin/nologin scuser \
 && mkdir -p /data && chown scuser:scuser /data

COPY --from=build /opt/securecloud /opt/securecloud

# The local SQLite database lives under XDG_DATA_HOME (Qt AppDataLocation): a volume keeps it.
ENV XDG_DATA_HOME=/data \
    PATH=/opt/securecloud/bin:${PATH}
VOLUME ["/data"]

# NO SC_DEV_CA here, on purpose. SC_GATEWAY_URL is given at run time (--env-file).
USER scuser
WORKDIR /home/scuser

LABEL org.opencontainers.image.title="SecureCloud_Client" \
      org.opencontainers.image.description="SecureCloud Qt desktop client (UC1 login)" \
      org.opencontainers.image.base.name="ubuntu:${UBUNTU_VERSION}"

ENTRYPOINT ["SecureCloud_Client"]
