#!/usr/bin/env python3
"""FruitDoom: Doom on the phone, with Freedoom's levels. One page, the whole phone screen: twelve textures that app.c
repaints (phonekit.portrait_hd's 384 x 640 layout) with the game's picture and its own screens, which it draws itself.
Page 0 is the live page (Makefile: PHONE_LIVE_PAGE=0). Circle is the app's while a game or a sub-screen is up
(circle_int), and leaves the app from the start screen."""
import os, sys
# FruitBasket's layout tools: from the clone the Makefile names (FRUITBASKET), by default next to this folder
sys.path.insert(0, os.path.join(os.environ.get('FRUITBASKET') or os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'FruitBasket'), 'sdk', 'layout'))
from phonekit import App, look
from phonekit.portrait import portrait_hd
from phonekit.ui import LP, panel

ICON = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'icon.png')
app = App(name='FruitDoom', slug='fruitdoom', glyph='APP_ICON_AI_ASSISTANT_SMALL', icon=ICON if os.path.exists(ICON) else None,
          version='0.1.1', author='rigid94',
          description='Doom on the phone, with the free Freedoom levels',
          depiction='FruitDoom plays Doom on the phone: the classic engine (Chocolate Doom by way of doomgeneric) with '
                    'Freedoom: Phase 1, four free episodes and 36 levels, sound effects and music.\n'
                    'D-pad to move and turn, Cross to fire, Square to open doors, L1 / R1 to step aside. GTA does not pause '
                    'while you play.\nGot a WAD you own? Copy it to /data/fruitbasket/apps/fruitdoom/wads/ and choose it '
                    'on the start screen.\nUnofficial. Not made by or connected to id Software, ZeniMax or Rockstar Games.',
          header=False, **look.app_args())
app.circle_int()
W, H = 864, 1536


@app.screen
def screen():
    import pathlib
    from PIL import Image
    blank = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else 'build') / 'blank.png'
    blank.parent.mkdir(exist_ok=True, parents=True)
    if not blank.exists():
        Image.new('RGB', (256, 256), '#140c0c').save(blank)
    return panel('PANEL_FruitDoom', [portrait_hd(app, blank)], LP(W, H, ha='HALIGN_CENTER'))


app.main()
