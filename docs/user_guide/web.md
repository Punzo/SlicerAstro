# SlicerAstro in the web browser (Docker)

The SlicerAstro application is also published as a Docker image: the Linux
package of SlicerAstro on a desktop that is streamed to the web browser
([Selkies](https://github.com/linuxserver/docker-baseimage-selkies) of
LinuxServer). SlicerAstro starts by itself, maximized, and starts again if it
is closed. It runs on a Linux machine (a workstation, a server, a cloud
instance) and is used from any browser.

![SlicerAstro in Chrome: the Workbench with WEIN069 and its SoFiA mask, streamed from a server (the address is an example)](../images/web_browser.webp)

## Get the image

Each release of [SlicerAstroApp](https://github.com/Punzo/SlicerAstroApp/releases)
has the image in two forms:

- from the GitHub container registry:

  ```bash
  docker pull ghcr.io/punzo/slicerastroappweb:<version>
  ```

  (`latest` is the last stable release, `preview` the last preview release);

- as a file of the release, `SlicerAstroAppWeb-<version>.docker.tar.gz`
  (about 1.5 GB), without a registry:

  ```bash
  docker load -i SlicerAstroAppWeb-<version>.docker.tar.gz
  ```

  The image is then `slicerastroappweb:<version>`.

Docker names images in lower case only: the image is `slicerastroappweb`.

## Run

SlicerAstro renders the views with OpenGL: give the container the GPU of the
machine (the image finds it by itself and uses it to render and to encode the
video of the page).

NVIDIA (proprietary driver and the
[NVIDIA Container Toolkit](https://docs.nvidia.com/datacenter/cloud-native/container-toolkit/latest/install-guide.html)):

```bash
docker run -d --name slicerastro --shm-size=1g -p 3001:3001 \
  --runtime nvidia --gpus all --device /dev/nvidia-modeset \
  -e PASSWORD=<password> \
  -v slicerastro-config:/config \
  -v ~/data:/data \
  slicerastroappweb:<version>
```

Intel or AMD:

```bash
docker run -d --name slicerastro --shm-size=1g -p 3001:3001 \
  --device /dev/dri \
  -e PASSWORD=<password> \
  -v slicerastro-config:/config \
  -v ~/data:/data \
  slicerastroappweb:<version>
```

(with an image pulled from the registry:
`ghcr.io/punzo/slicerastroappweb:<version>`).

Open <https://localhost:3001> and accept the self-signed certificate of the
page. The browser asks a user name and a password: the user name is
`slicerastro` (`-e CUSTOM_USER=<name>` to change it), the password is the
one given with `PASSWORD`.

- `/config` is the home folder of the desktop: the settings of SlicerAstro,
  saved scenes, the downloaded sample data and the VO folder stay in the
  `slicerastro-config` volume when the container is removed.
- `-v ~/data:/data` (optional) shows a folder of the machine as `/data` in
  SlicerAstro. The side panel of the web page also uploads and downloads files
  (in `/config/Desktop`).
- `docker stop slicerastro` and `docker start slicerastro` stop and start it
  again; `docker rm -f slicerastro` removes the container (the volume stays).
- A new version: `docker rm -f slicerastro`, then `docker run` with the new
  image and the same volume.

### The GPU

- **NVIDIA:** the proprietary driver from NVIDIA (595.80 or newer; the
  drivers packaged by the Linux distributions often fail) and the NVIDIA
  Container Toolkit set up for Docker once
  (`sudo nvidia-ctk runtime configure --runtime=docker`, then
  `sudo systemctl restart docker`). Without `/dev/nvidia-modeset` on the
  machine: `sudo nvidia-modprobe --modeset`. OpenGL then runs on the GPU
  through Vulkan (Mesa zink), and the video is encoded on the GPU (NVENC).
- **Intel, AMD:** the drivers of the Linux kernel and Mesa; nothing to
  install. OpenGL and the video encoding (VA-API) run on the GPU.
- **Several GPUs:** the image chooses one (the NVIDIA GPU when it is given
  with `--gpus`, otherwise the first render node); choose another with
  `-e DRINODE=/dev/dri/renderD129 -e DRI_NODE=/dev/dri/renderD129` (the render
  nodes are listed by `ls /dev/dri`; the same node for both keeps the frames
  on the GPU).
- **Check:** the log of the container (`docker logs slicerastro`) says the
  GPU it found and the encoder of the video; in SlicerAstro, the Python
  console prints the renderer of the 3D view:
  `slicer.app.layoutManager().threeDWidget(0).threeDView().renderWindow().ReportCapabilities()`.
- **Without a GPU:** the same command without the `--runtime`, `--gpus` and
  `--device` options. The views are then rendered on the CPU (Mesa llvmpipe):
  fine for slices and small cubes, slow for large volume renderings.

Other settings of the desktop (resolution, encoder, frame rate, ...) are
environment variables of the base image: see the
[Selkies documentation](https://docs.linuxserver.io/selkies/).

### Virtual reality (AstroVR)

AstroVR works in the container when the headset streams from the same
machine with [WiVRn](https://github.com/WiVRn/WiVRn) (see
[Virtual reality](virtual_reality.md)) and the container has the GPU
(tested with NVIDIA). Start the WiVRn server on the machine first, then the
container with three more options:

```bash
  -e PUID=$(id -u) -e PGID=$(id -g) \
  -v /run/user/$(id -u)/wivrn:/opt/wivrn-ipc:ro \
  -v /var/lib/flatpak/app/io.github.wivrn.wivrn/current/active/files:/opt/wivrn:ro \
```

- `PUID`, `PGID`: the desktop of the container runs as your user, who may
  connect to the WiVRn server.
- `/opt/wivrn-ipc`: the folder of the socket of the WiVRn server (read-only).
- `/opt/wivrn`: the files of the Flatpak of WiVRn, with its OpenXR client
  library (the client must be the one of the server that runs).

The container then uses the WiVRn server of the machine (its log says
`OpenXR: the WiVRn server of the host`). After a restart of the WiVRn
server, restart the container too (`docker restart slicerastro`).

## Security

- Always set `PASSWORD`: without it the page has no sign in. Anyone who can
  open the page can run code in the container (the Python console of
  SlicerAstro).
- To use it over a network, put the container behind an HTTPS reverse proxy
  with a real certificate (e.g. [Caddy](https://caddyserver.com)) and publish
  the port only on the local interface (`-p 127.0.0.1:3001:3001`).

## Build the image

The image is built from the SlicerAstroApp sources and a Linux package of
SlicerAstro (`SlicerAstro-<version>-linux-amd64.tar.gz`: from a release, from
the `SlicerAstro-linux` artifact of a CI run, or built with `make package`,
see the build instructions of SlicerAstroApp). With the package in
`<package folder>`, in the SlicerAstroApp source folder:

```bash
docker build -t slicerastroappweb:<version> \
  --build-context package=<package folder> \
  --build-context app=. \
  Docker/web
.github/ci/smoke-test-web.sh slicerastroappweb:<version>
```

The smoke test starts the image, checks the page and its sign in, and runs
the smoke test of the application in the desktop of the container (modules,
Python packages, sky search, a FITS cube loaded).

The continuous integration of SlicerAstroApp builds and smoke-tests the image
for every change. For a release tag (`v*`) it pushes the image to the
registry and saves it to the file attached to the release.
