#!/bin/bash
# Builds one runtime image variant from the pins in versions.env, or prints its tags without building.
# Usage: build.sh tags|build <image-repo> <ubt20|ubt24> [node-major]
# Both commands print the floating tag, then the dated tag, one per line.

set -euo pipefail

SCRIPT_DIR=$(dirname "$(realpath "$0")")
readonly SCRIPT_DIR
readonly SUPPORTED_OS=(ubt20 ubt24)
readonly USAGE="Usage: build.sh tags|build <image-repo> <ubt20|ubt24> [node-major]"

function log() {
    echo "[runtime-images] $*" >&2
}

function die() {
    log "$*"
    exit 1
}

function require_pins() {
    local name
    for name in "$@"; do
        [ -n "${!name:-}" ] || die "$name is not set in versions.env"
    done
}

function image_tags() {
    local repo=$1 os=$2 node_major=$3
    local release="${os^^}_RELEASE"
    require_pins APT_SNAPSHOT "$release"
    local tag="ubt.${!release}${node_major:+-njs.$node_major}"
    printf '%s\n' "$repo:$tag" "$repo:$tag-$APT_SNAPSHOT"
}

function build_args() {
    local os=$1 node_major=$2
    local prefix=${os^^}
    local base="${prefix}_BASE_IMAGE" codename="${prefix}_CODENAME" packages="${prefix}_RUNTIME_PACKAGES"
    require_pins APT_SNAPSHOT "$base" "$codename" "$packages"
    printf '%s\n' \
        --build-arg "BASE_IMAGE=${!base}" \
        --build-arg "UBUNTU_CODENAME=${!codename}" \
        --build-arg "APT_SNAPSHOT=$APT_SNAPSHOT" \
        --build-arg "RUNTIME_PACKAGES=${!packages}"
    if [ -n "$node_major" ]; then
        local version="NODE${node_major}_VERSION" sha256="NODE${node_major}_SHA256"
        require_pins "$version" "$sha256"
        printf '%s\n' --build-arg "NODE_VERSION=${!version}" --build-arg "NODE_SHA256=${!sha256}"
    fi
}

function build_image() {
    local os=$1 node_major=$2
    shift 2
    local args
    args=$(build_args "$os" "$node_major")
    local -a docker_args tag_args=()
    mapfile -t docker_args <<<"$args"
    local tag
    for tag in "$@"; do
        tag_args+=(-t "$tag")
    done
    log "Building $*"
    docker build "${docker_args[@]}" "${tag_args[@]}" -f "$SCRIPT_DIR/Dockerfile" "$SCRIPT_DIR" >&2
}

function main() {
    (($# >= 3 && $# <= 4)) || die "$USAGE"
    local command=$1 repo=$2 os=$3 node_major=${4:-}
    [[ " ${SUPPORTED_OS[*]} " == *" $os "* ]] || die "Unsupported OS '$os'. Expected one of: ${SUPPORTED_OS[*]}"

    # shellcheck source=versions.env
    source "$SCRIPT_DIR/versions.env"

    local output
    output=$(image_tags "$repo" "$os" "$node_major")
    local -a tags
    mapfile -t tags <<<"$output"

    case "$command" in
    tags) ;;
    build) build_image "$os" "$node_major" "${tags[@]}" ;;
    *) die "$USAGE" ;;
    esac
    printf '%s\n' "${tags[@]}"
}

main "$@"
