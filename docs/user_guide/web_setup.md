# Install SlicerAstro on a server

This page shows how to start SlicerAstro on a Linux computer and open it in a web browser. It
takes one command. [What the server needs](web/hardware.md) says which hardware to choose. To try it without a server, use
[GitHub Codespaces](web/codespaces.md).

## Step 1: Prepare the computer

You need Linux and [Docker](https://docs.docker.com/engine/install/). For the graphics card:

- **Intel or AMD:** nothing to install.
- **NVIDIA:** install the driver from NVIDIA (595.80 or newer) and the
  [NVIDIA Container Toolkit](https://docs.nvidia.com/datacenter/cloud-native/container-toolkit/latest/install-guide.html).
  Then connect the toolkit to Docker, once:

  ```bash
  sudo nvidia-ctk runtime configure --runtime=docker
  sudo systemctl restart docker
  ```

## Step 2: Start SlicerAstro

Choose your graphics card and copy the command. Before you run it, change two things:

- `choose-a-password`: the password to open SlicerAstro;
- `~/data`: the folder with your cubes.

::::{tab-set}

:::{tab-item} Intel or AMD
```bash
docker run -d --name slicerastro --shm-size=1g \
  -p 127.0.0.1:3001:3001 \
  --device /dev/dri \
  -e PASSWORD=choose-a-password \
  -v slicerastro-config:/config \
  -v ~/data:/data \
  ghcr.io/punzo/slicerastroappweb:preview
```
:::

:::{tab-item} NVIDIA
```bash
docker run -d --name slicerastro --shm-size=1g \
  -p 127.0.0.1:3001:3001 \
  --runtime nvidia --gpus all --device /dev/nvidia-modeset \
  -e PASSWORD=choose-a-password \
  -v slicerastro-config:/config \
  -v ~/data:/data \
  ghcr.io/punzo/slicerastroappweb:preview
```
:::

:::{tab-item} No graphics card
```bash
docker run -d --name slicerastro --shm-size=1g \
  -p 127.0.0.1:3001:3001 \
  -e PASSWORD=choose-a-password \
  -v slicerastro-config:/config \
  -v ~/data:/data \
  ghcr.io/punzo/slicerastroappweb:preview
```

The processor draws the views: fine for 2D views and small cubes, slow for large cubes in 3D.
:::
::::

The first time, Docker downloads SlicerAstro (more than 1 GB).

## Step 3: Open it in the browser

1. On the same computer, open <https://localhost:3001>.
2. The browser warns about the certificate, because the computer made it itself. Accept it.
3. Sign in with the user `slicerastro` and your password.

## Step 4: Find your files

| In SlicerAstro | What it is |
| --- | --- |
| `/data` | Your data folder (`~/data` in the command) |
| `/config` | The home folder: settings, scenes and results. It is kept when you update SlicerAstro |
| `/config/Desktop` | The files that you exchange with the browser: use the side panel of the page to upload and download them |

## Everyday use

| To | Command |
| --- | --- |
| Stop | `docker stop slicerastro` |
| Start again | `docker start slicerastro` |
| See the messages | `docker logs slicerastro` |
| Update | `docker pull ghcr.io/punzo/slicerastroappweb:preview`, then `docker rm -f slicerastro`, then the command of step 2 |

Closing the browser does not stop SlicerAstro. When you open the page again, you find your work
as you left it.

## Next

- [Give access](web/access.md) from another computer, or to several people.
- [Options and problems](web/options.md): versions, graphics cards, virtual reality, servers without internet.
