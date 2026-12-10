"""Build the self-hosted ProjectMandy site from an explicit original-file list."""
from __future__ import annotations

import argparse
import hashlib
from html.parser import HTMLParser
import json
from pathlib import Path
from urllib.parse import urlsplit
import zipfile

ROOT = Path(__file__).resolve().parents[1]
VERSION = 'v1.3.0-r2'
SOURCES = ('index.html', 'styles.css', 'app.js')
DEPLOY = ('compose.yaml', 'nginx.conf', 'README.md')
ASSETS = {
    'assets/projectmandy-banner.png': ('projectmandy-banner.png', '90c286773210177d3f0b3853058f5eb19083e470d214794fd8e54d2c55257d8b'),
    'assets/launcher/launcher-icon.ico': ('projectmandy-icon.ico', 'b517b7d52709df654bfcbbf710d89f79caa5b6f1b1128202013cde8a3a9860c9'),
}


def digest(raw):
    return hashlib.sha256(raw).hexdigest()


def read_source(name):
    path = ROOT / name
    if path.is_symlink() or not path.is_file() or not path.resolve().is_relative_to(ROOT):
        raise ValueError('A contained regular site source is required: ' + name)
    raw = path.read_bytes()
    if len(raw) > 4 << 20:
        raise ValueError('Site input exceeds its size bound: ' + name)
    return raw


class Links(HTMLParser):
    def __init__(self):
        super().__init__()
        self.local = set()
        self.ids = set()
        self.fragments = set()
        self.headings = 0

    def handle_starttag(self, tag, attrs):
        values = dict(attrs)
        if values.get('id'):
            if values['id'] in self.ids:
                raise ValueError('Duplicate HTML ID: ' + values['id'])
            self.ids.add(values['id'])
        if tag == 'h1':
            self.headings += 1
        for key in ('src', 'href'):
            value = values.get(key)
            if not value:
                continue
            parts = urlsplit(value)
            if parts.scheme or parts.netloc:
                continue
            if parts.path:
                self.local.add(parts.path.lstrip('/'))
            elif parts.fragment:
                self.fragments.add(parts.fragment)


def build(output, archive=None):
    output = Path(output).resolve()
    if output == ROOT or (output.is_relative_to(ROOT) and output != ROOT / 'site/dist'):
        raise ValueError('Choose a new output directory outside source, or site/dist')
    if output.exists():
        raise ValueError('Output already exists; choose a new directory to preserve it')
    payload = {'www/' + name: read_source('site/' + name) for name in SOURCES}
    for name, raw in payload.items():
        text = raw.decode('utf-8')
        if any(marker in text for marker in ('\ufffd','\u00c2\u00b7','\u00e2\u20ac','\u00e2\u2020')):
            raise ValueError('Site text contains a likely encoding artifact: ' + name)
    for source, (name, expected) in ASSETS.items():
        raw = read_source(source)
        if digest(raw) != expected:
            raise ValueError('Branding differs from the reviewed asset: ' + source)
        payload['www/assets/' + name] = raw
    for name in DEPLOY:
        payload[name] = read_source('site/' + name)
    payload['LICENSE'] = read_source('LICENSE')
    payload['BRANDING.md'] = read_source('assets/BRANDING.md')
    links = Links()
    links.feed(payload['www/index.html'].decode('utf-8'))
    if links.headings != 1 or not links.fragments <= links.ids:
        raise ValueError('The site needs one main heading and valid local anchors')
    for name in links.local:
        if '..' in Path(name).parts or 'www/' + name not in payload:
            raise ValueError('Missing or unsafe local page resource: ' + name)
    manifest = dict(schema='ProjectMandy.WebsiteBundle', version=1, product=VERSION,
        domain='projectmandy.com', hosting='Self-hosted static files; Nginx Proxy Manager terminates HTTPS',
        files=[dict(path=name, bytes=len(raw), sha256=digest(raw)) for name, raw in sorted(payload.items())])
    payload['MANIFEST.json'] = (json.dumps(manifest, indent=2) + '\n').encode()
    output.mkdir(parents=True)
    for name, raw in payload.items():
        path = output / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(raw)
    result = dict(output=str(output), files=len(payload), local_resources_checked=len(links.local))
    if archive is not None:
        archive = Path(archive).resolve()
        if archive.is_relative_to(output):
            raise ValueError('Keep the ZIP outside its output directory')
        with zipfile.ZipFile(archive, 'x', zipfile.ZIP_DEFLATED, compresslevel=6) as z:
            for name, raw in sorted(payload.items()):
                info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
                info.create_system = 3
                info.external_attr = 0o100644 << 16
                info.compress_type = zipfile.ZIP_DEFLATED
                z.writestr(info, raw, compresslevel=6)
        with zipfile.ZipFile(archive) as z:
            if z.testzip() is not None:
                raise ValueError('Website ZIP failed its integrity check')
        result.update(archive=str(archive), sha256=digest(archive.read_bytes()), bytes=archive.stat().st_size)
        archive.with_suffix(archive.suffix + '.sha256').write_text(result['sha256'] + '  ' + archive.name + '\n', encoding='ascii')
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=ROOT / 'site/dist')
    parser.add_argument('--archive', type=Path)
    args = parser.parse_args()
    print(json.dumps(build(args.output, args.archive), indent=2))
