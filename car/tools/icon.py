#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws the app's two icons: a moon over a gamepad."""
import os
from PIL import Image, ImageDraw

here = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'app')
S = 8


def icon(name, ground, light):
    im = Image.new('RGBA', (96 * S, 96 * S))
    d = ImageDraw.Draw(im)
    def s(*v): return [x * S for x in v]
    d.rounded_rectangle(s(2, 2, 94, 94), 20 * S, fill=ground)
    moon = Image.new('L', im.size)
    m = ImageDraw.Draw(moon)
    m.ellipse(s(30, 12, 66, 48), fill=255)
    m.ellipse(s(41, 6, 75, 40), fill=0)
    im.paste(Image.new('RGBA', im.size, light), (0, 0), moon)
    d.rounded_rectangle(s(20, 54, 76, 78), 12 * S, fill=light)
    d.ellipse(s(14, 58, 38, 86), fill=light)
    d.ellipse(s(58, 58, 82, 86), fill=light)
    d.polygon(s(34, 78, 62, 78, 56, 90, 40, 90), fill=ground)
    d.rectangle(s(26, 64, 40, 68), fill=ground)
    d.rectangle(s(31, 59, 35, 73), fill=ground)
    d.ellipse(s(56, 65, 62, 71), fill=ground)
    d.ellipse(s(64, 59, 70, 65), fill=ground)
    im.resize((96, 96), Image.LANCZOS).save(os.path.join(here, name))


icon('Icon_active.png', '#25304A', '#DCE7FF')
icon('Icon_activepressed.png', '#8FB4FF', '#14203A')
