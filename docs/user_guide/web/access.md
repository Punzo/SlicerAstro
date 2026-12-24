# Give access to other people

After the [installation](../web_setup.md), SlicerAstro can be opened only on the server itself. This protects it: **who opens
the page can also run programs on the server**, inside the container. This page shows two safe ways to reach it from another
computer, and how to give a SlicerAstro to each person.

## From another computer

### With SSH (the simplest)

You need an account on the server. On **your** computer, run this command and leave it open:

```bash
ssh -N -L 3001:127.0.0.1:3001 user@server
```

Then open <https://localhost:3001> in your browser, as in step 3 of the installation.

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

## For several people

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
| `DRINODE`, `DRI_NODE` | The graphics card for this person ([how to choose it](options.md#choose-the-graphics-card)) |
| `/srv/data:/data:ro` | The shared data; `:ro` means that nobody can change them |

:::{warning}
A cube larger than the `--memory` limit cannot be opened. The system closes SlicerAstro, which
starts again empty.
:::

If several people share one graphics card, set the part of each one in
**Settings › 3D views › Graphics card memory**
([why](hardware.md#one-person-a-group-a-data-centre)).

:::{note}
Several graphics cards in one server have not been tested with SlicerAstro yet. The options above
follow the documentation of Docker, NVIDIA and Selkies.
:::
