# Options and problems

The options of the `docker run` command of the [installation](../web_setup.md#step-2-start-slicerastro).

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

## Choose the graphics card

SlicerAstro uses one card: the NVIDIA card given with `--gpus`, otherwise the first one of the
computer. To use another card:

- **Intel or AMD:** list the cards with `ls /dev/dri`, and add
  `-e DRINODE=/dev/dri/renderD129 -e DRI_NODE=/dev/dri/renderD129` (the same card in both).
- **NVIDIA:** write `--gpus '"device=1"'` in place of `--gpus all`.

## Without access to the internet

Each [release](https://github.com/Punzo/SlicerAstroApp/releases) also has the image as a file.
Copy it to the server and load it:

```bash
docker load -i SlicerAstroAppWeb-<version>.docker.tar.gz
```

Then use the name `slicerastroappweb:<version>` in the command of the installation.

## Virtual reality

[Virtual reality](../virtual_reality.md) works in the container if the headset is connected to the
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

## If something does not work

| Problem | What to do |
| --- | --- |
| The page does not open | Read `docker logs slicerastro`, and check the port in the address |
| The 3D view is slow | `docker logs slicerastro` says which graphics card was found. If there is none, check [step 1](../web_setup.md#step-1-prepare-the-computer) and the `--device` or `--gpus` option |
| NVIDIA: `/dev/nvidia-modeset` does not exist | Run `sudo nvidia-modprobe --modeset` on the server |
| NVIDIA: the card is not found | Use the driver from NVIDIA: the drivers packaged by the Linux distributions often fail |
| SlicerAstro starts again by itself, empty | The cube needs more memory than the server or its `--memory` limit has |

To build the image yourself, see the
[developer guide](../../developer_guide/build.md#the-docker-image-for-the-web-browser).
