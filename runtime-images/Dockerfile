# Runtime image for HotPocket instances. It carries no engine: the host mounts its build at /usr/local/bin/hotpocket.
ARG BASE_IMAGE
FROM ${BASE_IMAGE}

ARG UBUNTU_CODENAME
ARG APT_SNAPSHOT
ARG RUNTIME_PACKAGES
ARG NODE_VERSION=""
ARG NODE_SHA256=""
ENV DEBIAN_FRONTEND=noninteractive

# The base image has no CA certificates, so TLS to the snapshot is not verified.
# Packages stay verified through the snapshot's Release files, signed by the Ubuntu archive key.
RUN set -eux; \
    rm -f /etc/apt/sources.list /etc/apt/sources.list.d/*; \
    for pocket in "" -updates -security; do \
        echo "deb [check-valid-until=no signed-by=/usr/share/keyrings/ubuntu-archive-keyring.gpg] https://snapshot.ubuntu.com/ubuntu/${APT_SNAPSHOT} ${UBUNTU_CODENAME}${pocket} main universe"; \
    done >/etc/apt/sources.list.d/snapshot.list; \
    printf '%s\n' 'Acquire::Retries "5";' 'Acquire::https::snapshot.ubuntu.com::Verify-Peer "false";' >/etc/apt/apt.conf.d/99snapshot; \
    apt-get update; \
    apt-get install -y --no-install-recommends ${RUNTIME_PACKAGES} jq unzip; \
    if [ -n "${NODE_VERSION}" ]; then \
        manual_packages="$(apt-mark showmanual)"; \
        apt-get install -y --no-install-recommends curl xz-utils; \
        node_dist="node-v${NODE_VERSION}-linux-x64"; \
        curl -fsSL --retry 5 -o /tmp/node.tar.xz "https://nodejs.org/dist/v${NODE_VERSION}/${node_dist}.tar.xz"; \
        echo "${NODE_SHA256}  /tmp/node.tar.xz" | sha256sum -c -; \
        tar -xJf /tmp/node.tar.xz -C /tmp "${node_dist}/bin/node"; \
        install -m 0755 "/tmp/${node_dist}/bin/node" /usr/bin/node; \
        rm -rf /tmp/node.tar.xz "/tmp/${node_dist}"; \
        apt-mark auto '.*' >/dev/null; \
        apt-mark manual ${manual_packages} >/dev/null; \
        apt-get purge -y --auto-remove curl xz-utils; \
        node --version; \
    fi; \
    rm -rf /var/lib/apt/lists/*; \
    mkdir -p /usr/local/bin/hotpocket

ENTRYPOINT ["/usr/local/bin/hotpocket/hpcore"]
