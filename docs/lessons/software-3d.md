## From math to pixels

There is no graphics library in ez-lang. That is not a problem: a 3D renderer is just arithmetic, lists and a loop. This lesson walks through `examples/software3d.ez`, which spins a colored cube and writes one image per frame.

![A spinning colored cube rendered by ez-lang](assets/software3d.gif)

```text
transform -> clip -> project -> rasterize -> write PPM
```

Every stage is ordinary ez code. The only "trick" is choosing the right data shapes.

## Flat lists instead of nested objects

Object fields are scalar: `INTEGER`, `DECIMAL`, `TEXT` or `YESNO`. A field cannot be a list, and lists cannot be nested. So the renderer stores everything in flat `LIST OF DECIMAL` values:

| Thing | Layout |
|---|---|
| vector | a 3-value list `[x, y, z]` |
| matrix | a 16-value list, column-major |
| triangle | 12 values: 9 coordinates then `r, g, b` |
| mesh | one long list of triangles, 12 values each |
| framebuffer | one long list of `r, g, b` around 3 bytes per pixel |

This is not a workaround. Flat arrays are exactly what a rasterizer wants: no allocation inside the inner loop.

## Vectors and matrices

A matrix is applied to a point with four dot products. The fourth coordinate is `1` for a position:

```ez
MAKE mat_apply WITH m LIST OF DECIMAL, x DECIMAL, y DECIMAL, z DECIMAL, w DECIMAL AS LIST OF DECIMAL
  GIVE [
    m[0] * x + m[4] * y + m[8] * z + m[12] * w,
    m[1] * x + m[5] * y + m[9] * z + m[13] * w,
    m[2] * x + m[6] * y + m[10] * z + m[14] * w,
    m[3] * x + m[7] * y + m[11] * z + m[15] * w
  ];
END;
```

`mat_mul` composes transforms. A model matrix rotates the cube; a view matrix moves the camera; a projection matrix squashes the frustum into a cube. Multiplying them once per frame gives the MVP matrix, and every vertex goes through that one matrix:

```ez
SET model TO mat_mul(mat_rot_y(angle), mat_rot_x(tilt));
SET mvp TO mat_mul(proj, mat_mul(view, model));
```

The perspective matrix puts the camera at the origin looking down `-z`. After applying it, a vertex has a `w` that grows with distance, and dividing by `w` produces the perspective effect:

```ez
SET iw TO 1.0 / clip[3];
SET sx TO (clip[0] * iw + 1.0) * width / 2.0;
SET sy TO (1.0 - clip[1] * iw) * height / 2.0;
```

Vertices with `w <= 0` are behind the camera and are dropped.

## Building the cube

Each face is two triangles. The mesh literal is long, but it is only data:

```ez
MAKE cube_mesh WITH size DECIMAL AS LIST OF DECIMAL
  SET lo TO 0.0 - size / 2.0;
  SET hi TO size / 2.0;
  GIVE [
    lo, lo, lo,  hi, lo, lo,  hi, hi, lo,  1.00, 0.45, 0.15,
    lo, lo, lo,  hi, hi, lo,  lo, hi, lo,  1.00, 0.45, 0.15,
    -- ... ten more triangles ...
  ];
END;
```

`COUNT(mesh) / 12` is the triangle count. `FLOOR` turns that division back into an `INTEGER`, which list indexing requires.

## The rasterizer

For each triangle the renderer builds a screen-space bounding box and tests the center of every pixel inside it with three edge functions. If all three are non-negative, the pixel is inside the triangle:

```ez
SET e0 TO (x1 - fx) * (y2 - fy) - (x2 - fx) * (y1 - fy);
SET e1 TO (x2 - fx) * (y0 - fy) - (x0 - fx) * (y2 - fy);
SET e2 TO (x0 - fx) * (y1 - fy) - (x1 - fx) * (y0 - fy);
SET b0 TO e0 / area;
SET b1 TO e1 / area;
SET b2 TO e2 / area;

WHEN b0 >= 0.0 AND b1 >= 0.0 AND b2 >= 0.0 THEN
  -- b0, b1, b2 are the barycentric weights of this pixel
END;
```

The same weights interpolate depth. Instead of storing `z`, the renderer interpolates `1 / w`, which is linear in screen space. A larger `1 / w` means closer:

```ez
SET depth TO b0 * z0 + b1 * z1 + b2 * z2;
WHEN depth > zbuf[idx] THEN
  SET zbuf[idx] TO depth;
  SET pixels[idx * 3] TO cr;
  SET pixels[idx * 3 + 1] TO cg;
  SET pixels[idx * 3 + 2] TO cb;
END;
```

That is a complete z-buffer. Drawing order no longer matters.

## Writing the image

PPM is the simplest image format: a short text header, then three bytes per pixel. `WRITE_BYTES` writes the header text followed by a `LIST OF INTEGER` of byte values:

```ez
SET header TO "P6\n" + width + " " + height + "\n255\n";
DO WRITE_BYTES(path, header, bytes);
```

`bytes` is allocated once and reused for every frame, so the renderer does not grow a giant string or allocate inside the pixel loops.

## Run it

```console
$ mkdir -p frames && cd frames
$ ez run path/to/examples/software3d.ez
Rendering 60 frames at 320x240
...
Done. Wrote 60 PPM frames.
```

Then stitch the frames into a video with ffmpeg:

```console
$ ffmpeg -framerate 30 -i frame_%03d.ppm -pix_fmt yuv420p cube.mp4
```

A full 320x240, 60-frame render takes about a second on a phone.

## Things to try

- Change the colors in `cube_mesh`; every face is independent.
- Add a second cube by calling `cube_mesh` again with a different model matrix and a different offset.
- Rotate the camera instead of the cube by changing `mat_look_at`.
- Shade a face by multiplying its color with a light direction: a dot product and a clamp.
- Write a `triangle_mesh` for a pyramid, or load vertices from an `.obj` file with `READ_FILE`.

The pipeline does not care how many triangles you give it. Only the inner loop has to stay tight.
