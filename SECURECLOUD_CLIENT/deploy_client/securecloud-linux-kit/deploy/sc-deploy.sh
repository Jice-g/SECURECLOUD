#!/usr/bin/env bash
# =============================================================================
# sc-deploy.sh -- build, verify, deploy and run SecureCloud_Client in Docker.
#
# Usage:  deploy/sc-deploy.sh <command> [--mode MODE] [options]
#
# Commands
#   build     build the image for the mode (also runs the unit tests: ctest)
#   verify    security checks on the built image (demo flag, no CA, no key, non-root)
#   deploy    ensure everything exists: env file, data volume, image  (IDEMPOTENT)
#   run       start the Client in a container                          (IDEMPOTENT)
#   smoke     start headless (offscreen) for a few seconds: "does it start?"
#   status    show what exists for this mode
#   clean     remove the container and the image of this mode (keeps the data volume)
#
# Modes (the "switch")
#   production   real HTTPS gateway, system CAs only, NO SC_DEV_CA        (image :release)
#   development  real local gateway + your dev CA (--dev-ca FILE)        (image :release)
#   demo         fake gateway, no network. NEVER ship it                 (image :demo)
#
# Options
#   --mode MODE          production (default) | development | demo
#   --dev-ca FILE        development only: public dev-ca.pem on the HOST
#   --gateway-url URL    override SC_GATEWAY_URL (must be https)
#   --display KIND       auto (default) | x11 | wslg | offscreen
#
# Idempotent = running the same command N times leaves the same final state as running it once.
# =============================================================================
set -euo pipefail

# ----- constants -------------------------------------------------------------
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMAGE_REPO="${SC_IMAGE_REPO:-securecloud-client}"
ENV_DIR="${ROOT_DIR}/deploy/env"

# ----- defaults, overridden by flags ----------------------------------------
COMMAND="${1:-help}"; [[ $# -gt 0 ]] && shift
MODE="production"
DEV_CA=""
GATEWAY_URL=""
DISPLAY_KIND="auto"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --mode)        MODE="${2:?--mode needs a value}"; shift 2 ;;
    --dev-ca)      DEV_CA="${2:?--dev-ca needs a file}"; shift 2 ;;
    --gateway-url) GATEWAY_URL="${2:?--gateway-url needs a value}"; shift 2 ;;
    --display)     DISPLAY_KIND="${2:?--display needs a value}"; shift 2 ;;
    *) echo "ERROR: unknown option '$1'" >&2; exit 2 ;;
  esac
done

# ----- helpers ---------------------------------------------------------------
log()  { printf '[sc-deploy] %s\n' "$*"; }
fail() { printf '[sc-deploy] ERROR: %s\n' "$*" >&2; exit 1; }

# ----- the switch: one place maps a mode to its settings ---------------------
case "${MODE}" in
  production)  FLAVOR="release"; DEMO="OFF" ;;
  development) FLAVOR="release"; DEMO="OFF" ;;   # same binary as production, only the env differs
  demo)        FLAVOR="demo";    DEMO="ON"  ;;
  *) fail "unknown mode '${MODE}' (production | development | demo)" ;;
esac
IMAGE="${IMAGE_REPO}:${FLAVOR}"
CONTAINER="sc-client-${MODE}"
VOLUME="securecloud-data-${MODE}"          # one data volume per mode: never mix test and real data
ENV_FILE="${ENV_DIR}/${MODE}.env"

need_docker() {
  command -v docker >/dev/null 2>&1 || fail "docker not found. Install Docker Engine first."
  docker info >/dev/null 2>&1       || fail "the Docker daemon is not reachable (is it running? are you in the 'docker' group?)"
}

# ----- safety checks on the env file (production rules of the User Guide) ----
check_env_file() {
  # NB: must run in the main shell (not in a $(...) or < <(...) subshell), or fail() would not stop the script.
  [[ "${MODE}" != "demo" ]] || return 0                       # the demo gateway needs no configuration
  [[ -f "${ENV_FILE}" ]] || fail "missing ${ENV_FILE}"
  if [[ "${MODE}" == "development" && "${1:-}" == "run" ]]; then   # only needed to START the Client
    [[ -f "${DEV_CA}" ]] || fail "development mode needs --dev-ca <path to dev-ca.pem on this host>"
  fi
  if [[ "${MODE}" == "production" ]]; then
    if grep -Eq '^[[:space:]]*SC_DEV_CA=' "${ENV_FILE}"; then
      fail "SC_DEV_CA is forbidden in production (${ENV_FILE})"
    fi
    [[ -z "${DEV_CA}" ]] || fail "--dev-ca is forbidden in production"
  fi
  if [[ "${MODE}" != "demo" ]]; then
    local url
    url="${GATEWAY_URL:-$(grep -E '^SC_GATEWAY_URL=' "${ENV_FILE}" | tail -1 | cut -d= -f2-)}"
    [[ "${url}" == https://* ]] || fail "SC_GATEWAY_URL must start with https:// (got '${url}')"
  fi
}

# ----- commands --------------------------------------------------------------
cmd_build() {
  need_docker
  log "building ${IMAGE} (SC_DEMO_GATEWAY=${DEMO}); the unit tests run inside the build"
  local sha="unknown"
  if command -v git >/dev/null 2>&1 && git -C "${ROOT_DIR}" rev-parse --short HEAD >/dev/null 2>&1; then
    sha="$(git -C "${ROOT_DIR}" rev-parse --short HEAD)"
  fi
  # Re-running 'docker build' is idempotent: unchanged layers come from the cache.
  # --provenance=false: otherwise BuildKit stamps the build time in an attestation and the image ID
  # changes on every build even when every layer is identical (keep provenance ON in CI when publishing).
  docker build --target runtime --provenance=false \
    --build-arg SC_DEMO_GATEWAY="${DEMO}" \
    --build-arg GIT_SHA="${sha}" \
    -t "${IMAGE}" "${ROOT_DIR}"
}

cmd_verify() {
  need_docker
  docker image inspect "${IMAGE}" >/dev/null 2>&1 || fail "image ${IMAGE} not found: run 'build' first"
  local ok=1
  log "verifying ${IMAGE} for mode '${MODE}'"

  # 1. the demo flag recorded at build time must match the mode
  local info flag
  info="$(docker run --rm --entrypoint cat "${IMAGE}" /opt/securecloud/BUILD_INFO)"
  flag="$(printf '%s\n' "${info}" | sed -n 's/^sc_demo_gateway=//p')"
  if [[ "${flag}" == "${DEMO}" ]]; then log "OK   SC_DEMO_GATEWAY=${flag} (expected ${DEMO})"
  else log "FAIL SC_DEMO_GATEWAY=${flag}, expected ${DEMO}"; ok=0; fi

  # 2. no dev CA baked into the image environment
  if docker image inspect --format '{{json .Config.Env}}' "${IMAGE}" | grep -q 'SC_DEV_CA'; then
    log "FAIL SC_DEV_CA is set inside the image"; ok=0
  else log "OK   no SC_DEV_CA in the image environment"; fi

  # 3. no certificate or private key files in the application folders
  local leaks
  leaks="$(docker run --rm --entrypoint find "${IMAGE}" /opt /home /data \
            \( -name '*.pem' -o -name '*.key' -o -name '*.p12' -o -name 'dev-ca*' \) 2>/dev/null || true)"
  if [[ -z "${leaks}" ]]; then log "OK   no .pem/.key/.p12 in /opt /home /data"
  else log "FAIL secret-like files found:"; printf '       %s\n' ${leaks}; ok=0; fi

  # 4. runs as a non-root user
  local user
  user="$(docker image inspect --format '{{.Config.User}}' "${IMAGE}")"
  if [[ -n "${user}" && "${user}" != "root" && "${user}" != "0" ]]; then log "OK   runs as user '${user}'"
  else log "FAIL the image runs as root"; ok=0; fi

  [[ ${ok} -eq 1 ]] || fail "verification FAILED"
  log "verification passed"
}

cmd_deploy() {
  need_docker
  # 1. env file: create it from its example if missing, NEVER overwrite an existing one
  if [[ ! -f "${ENV_FILE}" && -f "${ENV_FILE}.example" ]]; then
    cp "${ENV_FILE}.example" "${ENV_FILE}"; log "created ${ENV_FILE} from its example"
  fi
  check_env_file
  # 2. data volume: create only if absent
  if docker volume inspect "${VOLUME}" >/dev/null 2>&1; then log "volume ${VOLUME} already there"
  else docker volume create "${VOLUME}" >/dev/null; log "created volume ${VOLUME}"; fi
  # 3. image: build (cache makes this a no-op when nothing changed) then verify
  cmd_build
  cmd_verify
  log "deploy done for mode '${MODE}'. Start it with: deploy/sc-deploy.sh run --mode ${MODE}"
}

# Display options for the container, according to --display.
display_args() {
  local kind="${DISPLAY_KIND}"
  if [[ "${kind}" == "auto" ]]; then
    if   [[ -d /mnt/wslg/.X11-unix && -n "${DISPLAY:-}" ]]; then kind="wslg"
    elif [[ -n "${DISPLAY:-}" && -d /tmp/.X11-unix ]];       then kind="x11"
    else kind="offscreen"; fi
  fi
  case "${kind}" in
    wslg)      echo "-v /tmp/.X11-unix:/tmp/.X11-unix -v /mnt/wslg:/mnt/wslg -e DISPLAY=${DISPLAY} -e QT_QPA_PLATFORM=xcb -e QT_X11_NO_MITSHM=1" ;;
    x11)       echo "-v /tmp/.X11-unix:/tmp/.X11-unix -e DISPLAY=${DISPLAY} -e QT_QPA_PLATFORM=xcb -e QT_X11_NO_MITSHM=1" ;;
    offscreen) echo "-e QT_QPA_PLATFORM=offscreen" ;;
    *) fail "unknown --display '${kind}'" ;;
  esac
}

run_args() {
  local args=(--name "${CONTAINER}" -v "${VOLUME}:/data")
  # Hardening: nothing writable except /data, /tmp and the home folder (in RAM).
  if [[ "${SC_HARDEN:-1}" == "1" ]]; then
    args+=(--read-only --tmpfs /tmp --tmpfs /home/scuser:uid=10001
           --cap-drop ALL --security-opt no-new-privileges)
  fi
  if [[ "${MODE}" != "demo" ]]; then
    args+=(--env-file "${ENV_FILE}")
    [[ -z "${GATEWAY_URL}" ]] || args+=(-e "SC_GATEWAY_URL=${GATEWAY_URL}")
  fi
  if [[ "${MODE}" == "development" ]]; then
    args+=(-v "${DEV_CA}:/certs/dev-ca.pem:ro" -e SC_DEV_CA=/certs/dev-ca.pem
           --add-host host.docker.internal:host-gateway)   # reach a Gateway running on the host
  fi
  printf '%s\n' "${args[@]}"
}

cmd_run() {
  need_docker
  docker image inspect "${IMAGE}" >/dev/null 2>&1 || fail "image ${IMAGE} not found: run 'deploy' first"
  check_env_file run
  # Idempotent: already running -> nothing to do.
  if [[ "$(docker inspect -f '{{.State.Running}}' "${CONTAINER}" 2>/dev/null || true)" == "true" ]]; then
    log "${CONTAINER} is already running: nothing to do"; return 0
  fi
  docker rm -f "${CONTAINER}" >/dev/null 2>&1 || true   # remove a stopped leftover with the same name
  local -a RUN_ARGS DISP_ARGS
  mapfile -t RUN_ARGS < <(run_args)
  read -r -a DISP_ARGS <<< "$(display_args)"
  log "starting ${CONTAINER} from ${IMAGE}"
  local -a TTY_ARGS=()
  [[ -t 0 && -t 1 ]] && TTY_ARGS=(-it)          # a terminal is only needed when one exists (not in CI)
  docker run --rm "${TTY_ARGS[@]}" "${RUN_ARGS[@]}" "${DISP_ARGS[@]}" "${IMAGE}"
}

cmd_smoke() {
  need_docker
  docker image inspect "${IMAGE}" >/dev/null 2>&1 || fail "image ${IMAGE} not found: run 'deploy' first"
  check_env_file run
  local -a RUN_ARGS
  mapfile -t RUN_ARGS < <(run_args)
  docker rm -f "${CONTAINER}-smoke" >/dev/null 2>&1 || true
  log "smoke test: 6 seconds headless (offscreen). Exit 124 means: still alive = it started."
  set +e
  timeout 6 docker run --rm "${RUN_ARGS[@]/${CONTAINER}/${CONTAINER}-smoke}" \
      -e QT_QPA_PLATFORM=offscreen "${IMAGE}"
  local rc=$?
  set -e
  docker rm -f "${CONTAINER}-smoke" >/dev/null 2>&1 || true
  if [[ ${rc} -eq 124 ]]; then log "SMOKE OK: the Client started and stayed alive"
  else fail "SMOKE FAILED: the Client exited early with code ${rc}"; fi
}

cmd_status() {
  need_docker
  log "mode=${MODE} image=${IMAGE} container=${CONTAINER} volume=${VOLUME}"
  docker image inspect "${IMAGE}"   >/dev/null 2>&1 && log "image:     present" || log "image:     MISSING"
  docker volume inspect "${VOLUME}" >/dev/null 2>&1 && log "volume:    present" || log "volume:    MISSING"
  local state
  state="$(docker ps -a --filter "name=^${CONTAINER}$" --format '{{.Status}}' 2>/dev/null | head -1)"
  log "container: ${state:-none}"
  if [[ "${MODE}" == "demo" ]]; then log "env file:  not used in demo mode"
  elif [[ -f "${ENV_FILE}" ]]; then log "env file:  ${ENV_FILE}"
  else log "env file:  MISSING (${ENV_FILE}) -> run 'deploy'"; fi
}

cmd_clean() {
  need_docker
  docker rm -f "${CONTAINER}" >/dev/null 2>&1 || true
  docker rmi "${IMAGE}" >/dev/null 2>&1 || true
  log "removed container and image for '${MODE}'. The data volume ${VOLUME} is kept on purpose."
  log "(to delete the data too: docker volume rm ${VOLUME})"
}

case "${COMMAND}" in
  build)  cmd_build ;;   verify) cmd_verify ;;  deploy) cmd_deploy ;;
  run)    cmd_run ;;     smoke)  cmd_smoke ;;   status) cmd_status ;;
  clean)  cmd_clean ;;
  help|-h|--help) sed -n '2,32p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//' ;;
  *) fail "unknown command '${COMMAND}' (try: help)" ;;
esac
