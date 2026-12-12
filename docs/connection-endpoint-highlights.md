# Connection endpoint highlights

In the normal **Move** mouse mode, left-click either endpoint of a connection
arrow to highlight its entire line. Click either endpoint again to restore its
normal appearance. More than one connection can be highlighted at a time.

A highlighted line is fully opaque, including its middle and any segment
crossing layers, and is 60% thicker. Its arrowheads are also fully opaque.
The existing connection color is retained, including red for invalid exits.
The highlight draws over the map to make the complete route easy to trace.

Highlights remain active while panning, changing layers and switching tools.
Dragging, modified clicks and connection editing tools keep their existing
behavior. Rapid repeated clicks toggle in the same way as separate clicks.
Ordinary adjacent room exits without a separately drawn arrow are not targets.
If endpoints overlap, the closest endpoint is selected; a shared endpoint can
be disambiguated by clicking the connection's other end.

This is session-only display state. It is never written to map files or settings.
Quitting or unloading the map clears it; deleted connections are also removed.
Arrows and their highlights follow the existing detail cutoff when zoomed out.

The feature works with the normal connection color by itself. When combined
with the connection-length color feature, highlighted lines retain their length
and origin-based color. Toggling a highlight draws only the affected connections
over the cached map and does not rebuild terrain meshes.
