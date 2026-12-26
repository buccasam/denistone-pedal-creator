#!/usr/bin/env python3
"""Builds the web app's icons from the Denistone logo, images/logo.png (needs Pillow).

The emblem (the bow, without the name under it) on a light round badge, so it shows on light and dark browser
tabs alike: the logo's navy is lost on dark ones. Writes img/favicon.ico (16, 32, 48 px), img/icon-192.png and
img/apple-touch-icon.png (180 px). Run it again only if the logo changes.
"""
import os

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', '..', '..', 'images', 'logo.png')
OUT = os.path.join(HERE, 'img')
EMBLEM = (200, 134, 827, 792)  # The bow and its rings, in logo pixels: the name is below
BADGE = (244, 241, 234, 255)   # Warm off-white


def icon(size, badge=True):
    """The emblem centred on a round badge, size x size px, drawn 4x larger and scaled down for smooth edges."""
    big = size * 4
    im = Image.new('RGBA', (big, big), (0, 0, 0, 0))
    if badge:
        ImageDraw.Draw(im).ellipse((0, 0, big - 1, big - 1), fill=BADGE)
    emblem = Image.open(SRC).convert('RGBA').crop(EMBLEM)
    fit = big * (0.80 if badge else 0.96)  # Inside the badge's circle, with a margin
    scale = fit / max(emblem.size)
    emblem = emblem.resize((round(emblem.width * scale), round(emblem.height * scale)), Image.LANCZOS)
    im.alpha_composite(emblem, ((big - emblem.width) // 2, (big - emblem.height) // 2))
    return im.resize((size, size), Image.LANCZOS)


if __name__ == '__main__':
    icon(48).save(os.path.join(OUT, 'favicon.ico'), sizes=[(16, 16), (32, 32), (48, 48)])
    icon(192).save(os.path.join(OUT, 'icon-192.png'), optimize=True)
    # iOS puts its own rounded square around it: a full square of the badge colour, no circle
    sq = Image.new('RGBA', (180, 180), BADGE)
    sq.alpha_composite(icon(180, badge=False).resize((150, 150), Image.LANCZOS), (15, 15))
    sq.convert('RGB').save(os.path.join(OUT, 'apple-touch-icon.png'), optimize=True)
    print('wrote favicon.ico, icon-192.png, apple-touch-icon.png in', OUT)
