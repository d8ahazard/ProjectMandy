# projectMandy.com

This is a buildless, self-hosted site for ProjectMandy. It uses the reviewed
illustrated branding and links directly to the published preview and creator
documentation. It contains no game files, generated catalogs, accounts,
analytics, remote fonts or required JavaScript dependencies.

The deployment ZIP is ready to serve. Building is only for maintainers.
Nothing here configures DNS or changes an existing Nginx Proxy Manager instance.

## Deploy the ready-made bundle

Extract the website ZIP onto the server that will serve the files. Its root has
`www/`, `compose.yaml` and `nginx.conf`. Keep those together, then run:

```sh
docker compose up -d
```

The supplied container serves `www/` over HTTP on host port **8088**, using the
[official NGINX image](https://hub.docker.com/_/nginx). It runs as UID/GID 101,
with read-only content and a temporary directory for NGINX runtime state. It
does not replace your existing NPM stack. Use `docker compose config --quiet`
to validate local Compose changes before starting it.

If you already have a static web server, serve the contents of `www/` instead.
No Python or Node service is needed in production.

## Connect Nginx Proxy Manager

Create one **Proxy Host** in your existing NPM:

| Field | Value |
| --- | --- |
| Domain Names | `projectmandy.com`, plus `www.projectmandy.com` if you configure its DNS |
| Scheme | `http` |
| Forward Hostname / IP | The LAN IP of the server running this website container |
| Forward Port | `8088` |
| Cache Assets | Off initially |
| Websockets Support | Not required |

Use the website server's LAN IP, rather than `localhost`, when NPM itself runs
in a separate container. If both services share a Docker network, you may use
`projectmandy-web` and its internal port **8080** instead of the published port.
Choose that network in your own Compose configuration; no external network name
is assumed by this bundle.

Point the domain's DNS to your NPM host as appropriate for your network. Once
DNS resolves, request/select the certificate in NPM's **SSL** tab and enable
**Force SSL**. TLS termination stays with NPM. The site has no login or API.
See the [NPM guide](https://nginxproxymanager.com/guide/) for its setup model.

Verify the page and the download link through `https://projectmandy.com` after
connecting it. Until you configure the host and DNS, the bundle is ready locally
and the domain is not being served by this project.

## Build from source

From the repository root with Python 3.10 or newer:

```sh
python site/build.py --output /path/to/new/projectmandy-site --archive /path/to/ProjectMandy-site.zip
```

On Windows, use ordinary Windows paths. The builder copies an explicit file
list, verifies the pinned branding hashes, validates local page resources and
anchors, and emits a manifest, ZIP and SHA256 file. It refuses to overwrite an
existing output. No source, private data, logs or game installation is copied
into `www/`.

For local preview only:

```sh
python -m http.server 8765 --bind 127.0.0.1 --directory /path/to/new/projectmandy-site/www
```

Open `http://127.0.0.1:8765`. Stop the preview when finished.

## Update a release link

The page pins its portable link and version to the reviewed release. Update the
version, download URL, feature copy and `site/build.py` together; then build a new
bundle. The site does not silently select a different backend or experimental
asset from GitHub.

Authored site code follows the repository's GPL-3.0-or-later license. Illustrated
branding is described in `assets/BRANDING.md` in source and `BRANDING.md` in the
bundle. Performance and catalog compatibility claims must match release evidence.
