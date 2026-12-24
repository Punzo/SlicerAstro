# Install SlicerAstro on a server

This page shows how to start SlicerAstro on a Linux computer and open it in a web browser. It
takes one command. To learn what it is for, and which hardware you need, read
[SlicerAstro on a server](web.md) first.

| I want to | Go to |
| --- | --- |
| Install it on a computer, for me | [Steps 1 to 4](#step-1-prepare-the-computer) |
| Open it from another computer | [Use it from another computer](#use-it-from-another-computer) |
| Give it to several people | [Several people](#several-people) |
| Try it without a server | [GitHub Codespaces](#github-codespaces) |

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

## Use it from another computer

In step 2, SlicerAstro can be opened only on the server itself. This protects it: **who opens the
page can also run programs on the server**, inside the container. There are two safe ways to reach
it from another computer.

### With SSH (the simplest)

You need an account on the server. On **your** computer, run this command and leave it open:

```bash
ssh -N -L 3001:127.0.0.1:3001 user@server
```

Then open <https://localhost:3001> in your browser, as in step 3.

### With a web address

If the server has a public name, for example `slicerastro.example.org`, a small web server can
give access with HTTPS and a valid certificate. With [Caddy](https://caddyserver.com), put this in
the `Caddyfile`:

```
slicerastro.example.org {
    reverse_proxy https://127.0.0.1:3001 {
        transport http {
            tls_insecure_skip_verify
        }
    }
}
```

Open the ports 80 and 443 of the server, and not the port 3001. The option
`tls_insecure_skip_verify` concerns only the connection inside the server, from Caddy to
SlicerAstro.

## Several people

Start one container for each person, each with its own name, port, password and settings volume.
All of them can read the same data. For example, for Anna:

```bash
docker run -d --name slicerastro-anna --shm-size=1g \
  -p 127.0.0.1:3002:3001 \
  --restart unless-stopped \
  --memory=64g --cpuset-cpus=0-7 \
  --device /dev/dri -e DRINODE=/dev/dri/renderD129 -e DRI_NODE=/dev/dri/renderD129 \
  -e PASSWORD=password-of-anna \
  -v slicerastro-anna:/config \
  -v /srv/data:/data:ro \
  ghcr.io/punzo/slicerastroappweb:preview
```

| Option | Why |
| --- | --- |
| `-p 127.0.0.1:3002:3001` | A different port for each person: 3001, 3002, … |
| `--restart unless-stopped` | SlicerAstro starts again after a reboot |
| `--memory`, `--cpuset-cpus` | The RAM and the processor cores for this person. Without a limit, one large cube can take the memory of everybody |
| `DRINODE`, `DRI_NODE` | The graphics card for this person ([how to choose it](#choose-the-graphics-card)) |
| `/srv/data:/data:ro` | The shared data; `:ro` means that nobody can change them |

:::{warning}
A cube larger than the `--memory` limit cannot be opened. The system closes SlicerAstro, which
starts again empty.
:::

If several people share one graphics card, set the part of each one in
**Settings › 3D views › Graphics card memory**
([why](web.md#one-person-a-group-a-data-centre)).

:::{note}
Several graphics cards in one server have not been tested with SlicerAstro yet. The options above
follow the documentation of Docker, NVIDIA and Selkies.
:::

## All the options

| Option | What it does |
| --- | --- |
| `:preview` | The version: `preview` is the last preview release, `latest` the last stable release. For a scientific project, use a [fixed version](https://github.com/Punzo/SlicerAstroApp/releases), e.g. `:2.0.0-2026-12-21` |
| `-e PASSWORD=…` | The password. **Always set it:** without it, the page is open to everybody who can reach it |
| `-e CUSTOM_USER=…` | A user name other than `slicerastro` |
| `-v ~/data:/data` | The data folder. Add `:ro` at the end to protect it from changes |
| `-v slicerastro-config:/config` | Where the settings and the results are kept |

The resolution, the frame rate and the quality of the video are options of Selkies, the software
that sends the window to the browser: see its
[documentation](https://docs.linuxserver.io/selkies/).

### Choose the graphics card

SlicerAstro uses one card: the NVIDIA card given with `--gpus`, otherwise the first one of the
computer. To use another card:

- **Intel or AMD:** list the cards with `ls /dev/dri`, and add
  `-e DRINODE=/dev/dri/renderD129 -e DRI_NODE=/dev/dri/renderD129` (the same card in both).
- **NVIDIA:** write `--gpus '"device=1"'` in place of `--gpus all`.

### Without access to the internet

Each [release](https://github.com/Punzo/SlicerAstroApp/releases) also has the image as a file.
Copy it to the server and load it:

```bash
docker load -i SlicerAstroAppWeb-<version>.docker.tar.gz
```

Then use the name `slicerastroappweb:<version>` in the command of step 2.

## If something does not work

| Problem | What to do |
| --- | --- |
| The page does not open | Read `docker logs slicerastro`, and check the port in the address |
| The 3D view is slow | `docker logs slicerastro` says which graphics card was found. If there is none, check step 1 and the `--device` or `--gpus` option |
| NVIDIA: `/dev/nvidia-modeset` does not exist | Run `sudo nvidia-modprobe --modeset` on the server |
| NVIDIA: the card is not found | Use the driver from NVIDIA: the drivers packaged by the Linux distributions often fail |
| SlicerAstro starts again by itself, empty | The cube needs more memory than the server or its `--memory` limit has |

## Virtual reality

[Virtual reality](virtual_reality.md) works in the container if the headset is connected to the
same computer with [WiVRn](https://github.com/WiVRn/WiVRn). It has been tested with an NVIDIA card.
Start WiVRn first, then SlicerAstro with these options in addition:

```bash
  -e PUID=$(id -u) -e PGID=$(id -g) \
  -v /run/user/$(id -u)/wivrn:/opt/wivrn-ipc:ro \
  -v /var/lib/flatpak/app/io.github.wivrn.wivrn/current/active/files:/opt/wivrn:ro \
```

They run SlicerAstro with your user, and give it the connection and the libraries of WiVRn
(installed as a Flatpak). If you restart WiVRn, restart SlicerAstro too:
`docker restart slicerastro`.

## GitHub Codespaces

[GitHub Codespaces](https://github.com/features/codespaces) runs SlicerAstro on a computer of
GitHub. You need only a GitHub account and a browser. There is no graphics card, so it is good for
a first try with small cubes.

:::{note}
This way has not been tested yet.
:::

1. Open <https://codespaces.new/Punzo/SlicerAstroApp>. In **Change options**, choose a machine with
   4 cores or more.
2. Wait a few minutes. SlicerAstro opens in a new tab. If it does not, open the **Ports** tab and
   click the globe beside **SlicerAstro** (3001).
3. Keep the port **private**: with a public port, everybody can run programs in your codespace.
4. When you are done, download your results, then stop and delete the codespace at
   <https://github.com/codespaces>.

GitHub gives a free monthly amount to personal accounts, and bills the rest; a stopped codespace
still uses storage. See the
[billing of Codespaces](https://docs.github.com/en/billing/concepts/product-billing/github-codespaces).

To build the image yourself, see the
[developer guide](../developer_guide/build.md#the-docker-image-for-the-web-browser).
