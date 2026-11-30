# Sashimono Runtime Images

Base images for HotPocket instances on hosts that build their own engine. An image provides the operating system, the libraries the engine links against and, optionally, Node.js. It carries no engine. sagent mounts the host's engine build read-only at `/usr/local/bin/hotpocket`, and the image's entrypoint runs `hpcore` from there.

## Layout
```
runtime-images/
├── README.md       this file
├── Dockerfile      one file for every OS and Node.js variant, through build args
├── versions.env    base image digests, apt snapshot, runtime packages, Node.js versions and checksums
└── build.sh        builds one variant, or prints its tags
```

The `Runtime images` workflow (`.github/workflows/runtime-images.yml`) builds every variant and pushes it to `RUNTIME_IMAGE_REPO` on Docker Hub. It runs on every push to `main.ci-implementation` that touches this folder or the workflow, and on demand. A variant whose suffixed tag is already on Docker Hub is skipped. It needs the repository variables `RUNTIME_IMAGE_REPO` and `DOCKERHUB_USERNAME` and the secret `DOCKERHUB_TOKEN`.

## Tags
| Tag | Contents |
| --- | --- |
| `ubt.20.04` | Ubuntu 20.04 |
| `ubt.20.04-njs.20` | Ubuntu 20.04 and Node.js 20 |
| `ubt.24.04` | Ubuntu 24.04 |
| `ubt.24.04-njs.20` | Ubuntu 24.04 and Node.js 20 |

Each tag is also published with the apt snapshot as a suffix, for example `ubt.20.04-njs.20-20261111T000000Z`. The workflow publishes a suffixed tag once and never overwrites it, so it always means the same image. The plain tag moves only when a new suffixed tag is published.

sagent reads the image OS from the `ubt.NN.04` token in the tag. A tag starting with `hp.` is a legacy image with the engine inside it.

## Building locally
Needs Docker and Bash. `build` builds the variant and `tags` only resolves its names. Both print the plain tag, then the suffixed tag.
```
runtime-images/build.sh build sankhaba/sashimono ubt20
runtime-images/build.sh build sankhaba/sashimono ubt24 20
runtime-images/build.sh tags sankhaba/sashimono ubt24 20
```

## Updating the pins
Every pin change needs a new `APT_SNAPSHOT`. The suffixed tags already published are never overwritten, so without a new snapshot the workflow skips every variant and nothing new is published.

Base image digests and the apt snapshot follow the same rules as the engine builder. See "Updating the pins" in hpcore `builder/README.md`. Keep `APT_SNAPSHOT` later than the creation time of every pinned base image.

Runtime packages must match `builder/packages/runtime-<os>.txt` in hpcore for the current engine release. The engine is compiled against those libraries, so a mismatch shows up as a missing shared library when `hpcore` starts.

Node.js. Take the checksum from the release's published list:
```
curl -fsSL https://nodejs.org/dist/v20.18.1/SHASUMS256.txt | grep linux-x64.tar.xz
```
A new Node.js major needs `NODE<major>_VERSION` and `NODE<major>_SHA256` in `versions.env` and a new value in the workflow's `node` matrix.

## Moving from hp.X tags
Old-style images such as `evernode/sashimono:hp.0.6.4-ubt.20.04-njs.20` keep working without changes until the network's legacy cut-over date. To move an instance to a host build:

1. Replace the image with the runtime tag for the same OS, for example `hp.0.6.4-ubt.20.04-njs.20` becomes `ubt.20.04-njs.20`.
2. Send the engine version in the lease as `engine_version`, for example `"0.6.6"`.
3. For a custom image whose tag doesn't contain `ubt.20.04` or `ubt.24.04`, also send `engine_os` (`ubt20` or `ubt24`).

The mount replaces the whole of `/usr/local/bin/hotpocket` inside the container. A custom image built `FROM evernode/hotpocket` that adds its own files to that folder loses them. Move those files to another folder before switching to a runtime image.
