"""Add a small factual footer to an actual capture; preserve every source pixel.

Requires Pillow. Outputs stay local; this helper never publishes images.
"""
import argparse
import hashlib
import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--label', default='')
    args = parser.parse_args()
    if args.capture.resolve() == args.output.resolve():
        parser.error('Keep the raw capture separate from the export')
    if len(args.label) > 60:
        parser.error('Use a short factual label (at most 60 characters)')
    source = Image.open(args.capture).convert('RGB')
    footer = 32
    export = Image.new('RGB', (source.width, source.height + footer), '#14131b')
    export.paste(source, (0, 0))
    try:
        font = ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf', 15)
    except OSError:
        font = ImageFont.load_default()
    draw = ImageDraw.Draw(export)
    draw.text((12, source.height + 6), args.label, font=font, fill='#e5e4eb')
    brand = 'ProjectMandy | Experimental preview'
    draw.text((source.width - draw.textlength(brand, font=font) - 12,
               source.height + 6), brand, font=font, fill='#aaa4bc')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    export.save(args.output, format='PNG')
    reloaded = Image.open(args.output).convert('RGB')
    assert reloaded.crop((0, 0, source.width, source.height)).tobytes() == source.tobytes()
    print(json.dumps({'raw': str(args.capture.resolve()),
                      'raw_sha256': hashlib.sha256(args.capture.read_bytes()).hexdigest(),
                      'export': str(args.output.resolve()),
                      'export_sha256': hashlib.sha256(args.output.read_bytes()).hexdigest(),
                      'label': args.label, 'source_pixels_preserved': True}))


if __name__ == '__main__':
    main()
