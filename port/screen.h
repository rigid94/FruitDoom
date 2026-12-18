// screen.h - the phone's screen as FruitDoom draws it: 384 x 640, on twelve textures (phonekit.portrait_hd).
#pragma once
#define FS_W 384
#define FS_H 640
#define FS_TILES 12
#define FS_TILE_LIST {{0, 0, 256}, {256, 0, 128}, {256, 128, 128}, {0, 256, 128}, {128, 256, 128}, {256, 256, 128}, \
                      {0, 384, 128}, {128, 384, 128}, {256, 384, 128}, {0, 512, 128}, {128, 512, 128}, {256, 512, 128}}
