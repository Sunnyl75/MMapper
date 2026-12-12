# Connection arrow colors

Enable **Preferences → Graphics → Colors → Color connection arrows by length**
to distinguish crossing connection arrows. The option is off by default and is
saved with the other graphics settings. Turning it off restores the configured
normal connection color.

Length is the 3D distance between room centers, measured in map grid units.
The same color is used for the line and its arrowheads. Ordinary adjacent
connections keep their existing drawing behavior.

| Length | Base color |
| --- | --- |
| Up to 1.7 | Violet |
| Over 1.7, up to 3.1 | Blue |
| Over 3.1, up to 4.2 | Cyan |
| Over 4.2, up to 6.2 | Green |
| Over 6.2, up to 10.4 | Yellow |
| Over 10.4, up to 24.35 | Orange |
| Over 24.35 | Pink |

Location chooses one of five nearby shades of each base color. Starting rooms
within the same 8×8-room area on a layer share a shade, including at negative
coordinates. Areas use fixed world coordinates, so colors remain stable while
panning, zooming and reloading. Adjacent areas may have different shades.
A one-way connection uses its source room. A two-way connection consistently
uses the endpoint first in coordinate order (z, then y, then x), so drawing it
from the other direction or layer does not change its color.

The existing 10% opacity in long line midsections and across layers is preserved.
Invalid connection indicators retain their red color and draw order.

The fixed length thresholds were fitted to crossing polylines in a 30,074-room
Arda map, with extra weight on a Moria test window. Equal-width bands would put
99.66% of its non-standard connections in one color. The chosen thresholds avoid
that collapse without scanning or reclassifying the whole map during rendering.
Colors are a tracing aid: identical lengths and nearby origins can still match,
and overlapping translucent strokes can blend.

For visual checking, enable the option in a busy Moria view and trace a long
arrow between its endpoints. Change layers, then toggle the option off and on.
Check that arrow geometry and fading stay the same, nearby origins in the same
length band share a shade, and the preference survives restarting MMapper.
