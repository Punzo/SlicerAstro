# SlicerAstro in the web browser

The SlicerAstro application is also published as a Docker image: the Linux
package of SlicerAstro on a desktop that is streamed to the web browser
([Selkies](https://github.com/linuxserver/docker-baseimage-selkies) of
LinuxServer). SlicerAstro starts by itself, maximized, and starts again if it
is closed. It is used from any browser, and runs:

- on a Linux machine of yours: a workstation, or a private server reached
  over the network (see [On a private server](#on-a-private-server));
- in [GitHub Codespaces](#in-github-codespaces): in the cloud of GitHub,
  with nothing to install, on your GitHub account.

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
- To use it over a network, publish the port only on the local interface
  (`-p 127.0.0.1:3001:3001`) and reach it through an SSH tunnel or an HTTPS
  reverse proxy with a real certificate (see the next section).

## On a private server

SlicerAstro on a Linux server (at your institute, or a cloud instance), used
from the browser of your computer:

1. On the server, install Docker (and, with an NVIDIA GPU, the NVIDIA
   Container Toolkit: see [The GPU](#the-gpu)), then start the container as in
   [Run](#run), with the port published only on the server itself, a
   password, and a restart policy (it starts again after a reboot of the
   server):

   ```bash
   docker run -d --name slicerastro --shm-size=1g -p 127.0.0.1:3001:3001 \
     --restart unless-stopped \
     --device /dev/dri \
     -e PASSWORD=<password> \
     -v slicerastro-config:/config \
     -v /srv/data:/data \
     ghcr.io/punzo/slicerastroappweb:<version>
   ```

   (the GPU options of [Run](#run) for NVIDIA, none without a GPU;
   `/srv/data` is an example: a data folder of the server).

2. Reach the page in one of two ways:

   - **An SSH tunnel** (nothing is opened on the network; for you, or a few
     people with an SSH account on the server). On your computer:

     ```bash
     ssh -N -L 3001:127.0.0.1:3001 <user>@<server>
     ```

     then open <https://localhost:3001> while the tunnel runs (accept the
     self-signed certificate, then sign in with `slicerastro` and the
     password).

   - **A web address with HTTPS** (e.g. `https://slicerastro.example.org`, a
     name of your domain pointing to the server): a reverse proxy on the
     server with a real certificate. With [Caddy](https://caddyserver.com),
     which gets the certificate from Let's Encrypt and passes the WebSocket of
     the page, the `Caddyfile`:

     ```
     slicerastro.example.org {
         reverse_proxy https://127.0.0.1:3001 {
             transport http {
                 tls_insecure_skip_verify
             }
         }
     }
     ```

     (`tls_insecure_skip_verify`: only the step from Caddy to the container,
     on the same server, uses the self-signed certificate of the image). Open
     the ports 80 and 443 of the server, not 3001. The page still asks the
     user name and the password of the container.

3. **Several users:** one container each, with its own name, port, volume and
   password (e.g. `-p 127.0.0.1:3002:3001 -v slicerastro-config-2:/config`),
   and one address or tunnel each. A container runs one desktop: people who
   share it see and move the same SlicerAstro.

4. **Updates:** `docker pull` the new version, `docker rm -f slicerastro`,
   then the same `docker run` with the new version: the settings and data in
   the volume stay.

## In GitHub Codespaces

[GitHub Codespaces](https://github.com/features/codespaces) runs the same
image in the cloud of GitHub: nothing to install, only a GitHub account and
a browser. The configuration is in SlicerAstroApp
(`.devcontainer/devcontainer.json`): the last preview release
(`ghcr.io/punzo/slicerastroappweb:preview`) on a machine of 4 cores and 16 GB
of memory or more.

```{note}
**Not tested yet**: the configuration of the codespace has not been tried in
a codespace.
```

1. Signed in to GitHub, open
   <https://codespaces.new/Punzo/SlicerAstroApp> (or, on the
   [SlicerAstroApp page](https://github.com/Punzo/SlicerAstroApp):
   **Code > Codespaces > Create codespace on main**). With *Change options*,
   choose a machine of 4 cores or more (8 cores render large cubes faster).
2. The first start downloads the image (a few minutes). The page of
   SlicerAstro then opens by itself in a new tab; if it does not, open the
   **Ports** tab of the codespace and the globe icon of the port
   **SlicerAstro** (3001).
3. The page is private: only you, signed in to GitHub, can open it, so it has
   no password of its own. Keep the port **private**: a public port lets
   anyone run code in your codespace (the Python console of SlicerAstro).
4. **Files:** the side panel of the page uploads and downloads files (in
   `/config/Desktop`). The sample data and the sky search download from the
   internet as on a computer.
5. **No GPU:** the views are rendered on the CPU: fine for slices and small
   cubes, slow for large volume renderings. AstroVR is not available.

**Costs:** Codespaces is not free like the continuous integration of public
repositories: the time and the storage of a codespace are billed to the
GitHub account that creates it. Personal accounts have a free monthly
allowance of core hours and storage (a 4-core machine uses 4 core hours per
hour); see [the billing of
Codespaces](https://docs.github.com/en/billing/concepts/product-billing/github-codespaces).
GitHub stops a codespace after 30 minutes without use (by default): stop it
yourself when you are done, and delete it at
<https://github.com/codespaces> when you no longer need it (a stopped
codespace still uses storage; deleting it deletes its files, so download your
results first).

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
