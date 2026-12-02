# TP wordstat -- multi-stage Dockerfile (C++17, STL only)
#
#   docker build -t wordstat:1.0 .
#   echo "a b a" | docker run --rm -i wordstat:1.0

# ---------- Stage 1: build (big image: compiler) ----------
FROM ubuntu:24.04 AS build
ARG DEBIAN_FRONTEND=noninteractive
RUN apt-get update \
 && apt-get install -y --no-install-recommends build-essential \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY src/ ./src/
RUN g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -o /wordstat src/wordstat.cpp
# Quality gate: the image is not produced if the self-tests fail.
RUN /wordstat --selftest

# ---------- Stage 2: runtime (small image: only the binary) ----------
FROM ubuntu:24.04 AS runtime
# libstdc++ is already in the Ubuntu base image: no apt-get needed here.
RUN useradd --create-home --uid 10001 --shell /usr/sbin/nologin appuser \
 && mkdir -p /data && chown appuser:appuser /data
COPY --from=build /wordstat /usr/local/bin/wordstat
# Default mode = production. Override at run time: docker run -e APP_MODE=test ...
ENV APP_MODE=production
VOLUME ["/data"]
USER appuser
WORKDIR /data
ENTRYPOINT ["wordstat"]
CMD ["--top", "5"]
