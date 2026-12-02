# Hillshade in plain MMapper

In **Preferences → Background Map**, select the aligned PNG under **Hillshade image**. The terrain helper's Bundled, Faine, and Nazgum PNGs contain their own alignment. For a custom PNG without embedded alignment, keep a world file with the same basename and the `.pgw` extension beside it.

The renderer blends the image once over outdoor ground on both the background and playable maps. It fades the overlay around city, indoor, tunnel, cavern, underwater and undefined rooms. The map keeps its usual flat terrain, room levels and picking. Walls and markers retain their normal draw order.

- Use **Hillshade opacity** to adjust the overall strength. The default is 35%. At 0%, the overlay is off.
- Raise **Hillshade black point** to deepen shadows. Lower **Hillshade white point** to brighten highlights. At 0% black and 100% white, the image uses its original tonal range.

The PNG uses transparent black for shadows and transparent white for highlights. The embedded `MUME geotransform` field uses GDAL order and gives the top-left image corner and pixel size in MMapper coordinates. The `.pgw` format uses the centre of the top-left pixel. Both formats must describe a north-up image with edges at whole room coordinates. The image can be up to 8,192 pixels on either side and up to 33,554,432 pixels in total, subject to the GPU's texture limit. Select **Reload** after replacing the PNG or its alignment file.

In the browser build, enter the path to a deployed PNG. If the image uses a world file, deploy it to the same directory in the virtual filesystem.

Organic Terrain has a separate lighting pipeline. Terrain shadows that follow the movement of the sun are a separate feature for that branch.
