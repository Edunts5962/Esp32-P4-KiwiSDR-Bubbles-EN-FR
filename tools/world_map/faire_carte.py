#!/usr/bin/env python3
# faire_carte.py - builds carte_monde.h: the world map (land / sea) of the "Map" screen.
# One point every 0.25 degree (1440 x 720), 1 bit per point: 129,600 bytes in the program.
# Source: global-land-mask Python package (MIT licence; NOAA GLOBE data, public domain).
#   pip install global-land-mask numpy
#   python3 faire_carte.py > ../../kiwi_console/carte_monde.h
import numpy as np
from global_land_mask import globe

L, H = 1440, 720
lat = 90 - (np.arange(H) + 0.5) * 180.0 / H
lon = -180 + (np.arange(L) + 0.5) * 360.0 / L
LON, LAT = np.meshgrid(lon, lat)
terre = globe.is_land(LAT, LON)
bits = np.packbits(terre.astype(np.uint8), axis=1, bitorder='big')      # 90 bytes per line
print("// carte_monde.h - land / sea world map, built by tools/world_map/faire_carte.py (do not edit by hand)")
print("// %d x %d points (0.25 degree), 1 bit per point, most significant bit to the west; line 0 to the north." % (L, H))
print("// Data: global-land-mask (MIT), from the NOAA GLOBE model (public domain).")
print("#pragma once\n#include <stdint.h>\n")
print("const int CARTE_L = %d, CARTE_H = %d;" % (L, H))
print("static const uint8_t CARTE_TERRE[%d] = {" % bits.size)
plat = bits.flatten()
for i in range(0, plat.size, 45):
    print("    " + ",".join(str(int(v)) for v in plat[i:i + 45]) + ",")
print("};")
