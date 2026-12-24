# Depth of Field — Parameter Reference

Screen-space depth of field post effect. It uses ring-based bokeh sampling driven by the scene depth.

The effect is turned on by **Depth Of Field** in the post-processing settings, and all its properties are in the **Depth Of Field Setup** group. Values in the "Range" columns are clamped by the property only where the column says **clamped**; elsewhere they are a suggested working range.

---

## Blur Models

The blur amount of a pixel (0 = sharp, 1 = full blur) comes from one of three models. The model depends on **Use Camera DOF Properties** and **Legacy Camera Focus Angle**:

| Use Camera DOF Properties | Legacy Camera Focus Angle | Model | Uses |
|---|---|---|---|
| Off | — | **Focus band** (the effect's own properties) | Focal Distance, Focal Range, Circle of confusion, F-Stop |
| On | On (default) | **Legacy thin lens**, the original formula | the camera Focus Angle in place of Focal Range; F-Stop, Circle of confusion |
| On | Off | **Camera lens**, the MotionBuilder camera DOF model | the camera Focus Angle and focal length; F-Stop |

All three share the sampling (Samples, Ring count, Blur Radius), the bokeh look, Blur Foreground, masking and the debug views.

---

## Focus Zone

These parameters define where the in-focus region sits in the scene and how wide it is.

| UI Name | Default | Range | Description |
|---|---|---|---|
| **Focal Distance** | 40.0 | 0.0 – far plane | Distance from the camera to the in-focus plane, in scene units (view depth). Objects at exactly this distance get no blur. Replaced by the camera focus distance, the Focus Object or the Focus Point when one of those is active (see [Focus Source](#focus-source)). |
| **Focal Range** | 4.0 | > 0 | Half-width of the in-focus zone in scene units, for the focus band model: objects within ±(the band) of the focal distance are sharp. Ignored by the camera lens model; replaced by the camera Focus Angle in the legacy model. |
| **Circle of confusion** | 3.0 | 0.1 – 10.0 | Circle of confusion in units of 0.01 mm (3.0 = 0.03 mm, standard 35 mm film). It scales the band width: above 3.0 the in-focus zone gets wider, below 3.0 narrower, and at 3.0 Focal Range is used as is. Also a factor of the legacy model; ignored by the camera lens model. |

> **Focus band model:** the in-focus band is `Focal Range × (Circle of confusion / 3.0)`. Outside the band the blur grows as `(|depth − focus| − band) / band`, eased with a smoothstep, reduced by 15 % behind the focal plane, scaled by the aperture (see F-Stop) and shaped with a power of 1.35, so the transition is never a hard cut. At f/1.4 the foreground reaches the full blur, and the background about 80 % of it.

---

## Aperture / Blur Amount

| UI Name | Default | Range | Description |
|---|---|---|---|
| **F-Stop** | 1.4 | 1.0 – 22.0, clamped | Lens aperture as an f-number: a higher value gives less blur. Used by all three models. **Focus band:** scaled by `1.4 / F-Stop` before the power of 1.35, so f/1.4 gives the full amount and at f/22 the strongest blur is about 40 times weaker. **Camera lens:** the blur width is scaled by `1.4 / F-Stop`, about 16 times narrower at f/22. **Legacy:** scaled by `1 / F-Stop`. |
| **Blur Radius** | 15.0 | 1.0 – 60.0 | Step between rings of the bokeh kernel, in pixels at full blur. The kernel reaches up to **Ring count × Blur Radius** pixels (60 px with the defaults, about 48 px for the background in the focus band model), plus up to 25 % with Noise. In the camera lens model it is the largest reach of a ring, so a lens blur wider than that is clamped. The legacy model sets it to 1.0 and ignores the property. |

---

## Sample Quality

Higher values produce smoother, rounder bokeh at the cost of GPU time. Use low values for preview and high values for final quality.

| UI Name | Default | Range | Notes |
|---|---|---|---|
| **Samples** | 4 | 1 – 12, clamped | Number of taps on the first (innermost) ring. Ring `i` has `i × Samples` taps. |
| **Ring count** | 4 | 1 – 32, clamped | Number of concentric sample rings around each pixel. More rings give a larger (see Blur Radius), smoother bokeh disk with a finer fill. Use at least 4 for a visible pentagon shape. |

> Total taps per pixel = `Samples × Rings × (Rings + 1) / 2`. With Samples = 4 and Ring count = 4 that is 40 taps. Each tap also reads the depth, and every pixel reads 4 more depth taps to look at its neighbours.
>
> A pixel also takes 15 % of the difference to its most blurred neighbour (3 pixels away), which softens the border between sharp and blurred areas. A pixel whose own blur and its neighbours' blur are all below 0.01 skips the sampling.

---

## Bokeh Shape

| UI Name | Default | Range | Description |
|---|---|---|---|
| **Pentagon** | Off | On / Off | Clips the bokeh disk to a five-sided aperture, the look of a 5-blade lens. Needs Samples ≥ 4 and Ring count ≥ 4 for a clean result. |
| **Pentagon feather** | 40.0 | 0.0 – 100.0, clamped | Softness of the pentagon edge (0.0 – 1.0 internally). Low values give a crisp edge, high values feather it. Around 30 – 50 is typical. |

---

## Highlights & Chromatic Aberration

Controls the look of bright out-of-focus highlights (specular spots, light sources) and lens fringing.

| UI Name | Default | Range | Description |
|---|---|---|---|
| **Highlight Threshold** | 50.0 | 0.0 – 100.0 | Luminance (0.0 – 1.0 internally) above which a sample counts as a highlight and gets a boost. The boost ramps in over the next 0.2 of luminance. Lower values affect more of the image. |
| **Highlight Gain** | 200.0 | 0.0 – 500.0 | Strength of the highlight boost (0.0 – 5.0 internally). A highlight sample is multiplied by `1 + 0.15 × gain × blur`, so 200 gives up to 1.3× at full blur. |
| **Bokeh Bias** | 50.0 | 0.0 – 100.0 | Weights samples toward the outer rings (0.0 – 1.0 internally). Higher values brighten the rim of the bokeh disk relative to its centre, like a real aperture edge. At 0 all rings have equal weight. |
| **Bokeh Fringe** | 70.0 | 0.0 – 100.0 | Chromatic aberration of each sample (0.0 – 1.0 internally). R, G and B are read from slightly different offsets (up to about a pixel at full blur), which gives a coloured fringe. At 0 there is no colour separation. |

---

## Foreground Blur

| UI Name | Default | Description |
|---|---|---|
| **Blur Foreground** | On | When on, objects in front of the focal plane are blurred as well. When off, every pixel closer than the focal distance stays sharp, up to the edges of an object, and only the background is blurred. Colours of a sharp object can still spread into the blurred background next to it. |

---

## Focus Source

The focus distance comes from one of the sources below. **Use Focus Point** is applied last, in the shader, so it wins over all the others.

| Priority | UI Name | Default | Description |
|---|---|---|---|
| 1 (shader) | **Use Focus Point** | Off | The focus distance is the scene depth under **Focus Point**, read every frame, so the effect re-focuses on whatever is under that point. It replaces only the focus distance: the blur model and its other values stay as they are. |
| — | **Focus Point** | (50, 50) | Screen position of the focus point, in percent of the view (0 – 100 on each axis, (0, 0) is the bottom left corner and (50, 50) is the centre). Only used when Use Focus Point is on. |
| 2 | **Use Camera DOF Properties** | Off | The focus distance is the scene camera's own focus distance, from its **Focus Distance Source**: the view depth of the camera interest, of the focus model, or **Focus Specific Distance**. It also switches the blur to a camera model (see [Camera DOF](#camera-dof)). Takes precedence over Auto Focus and the static Focal Distance. |
| 3 | **Auto Focus** | Off | With a **Focus Object** assigned, the focus distance is the view depth of that object, evaluated every frame, so the DOF follows an animated object. Ignored when Use Camera DOF Properties is on. |
| — | **Focus Object** | — | A scene model whose position drives Auto Focus. It takes one model. |
| — | **Create A Focus Object** | — | Button: creates a "Depth Of Field Focus" null in front of the current camera and connects it as the Focus Object. If one is already connected, it asks whether to delete or disconnect it first. |
| — | **Select A Focus Object** | — | Button: selects the connected Focus Object in the scene. |
| 4 | **Focal Distance** (static) | 40.0 | Used when none of the sources above is active. See [Focus Zone](#focus-zone). |

> **Priority example:** with both Use Camera DOF Properties and Use Focus Point on, the camera blur model is used, but it focuses at the depth under the Focus Point instead of the camera focus distance.

---

## Camera DOF

| UI Name | Default | Description |
|---|---|---|
| **Use Camera DOF Properties** | Off | Takes the focus distance (see [Focus Source](#focus-source)) and the **Focus Angle** from the scene camera, so the effect follows the camera DOF settings and their animation. |
| **Legacy Camera Focus Angle** | On | Only with Use Camera DOF Properties. **On:** the original behaviour. The Focus Angle is used as Focal Range in a thin lens formula on depths normalized by the far plane, and Blur Radius is set to 1.0. **Off:** the lens model of the MotionBuilder camera DOF. The blur width grows with `Focus Angle × focal length (in pixels) × |depth − focus| / (depth × focus)`, so the image is sharp at a zero focus angle and the blur follows the camera lens and zoom. An orthogonal camera gets no blur. |

In both camera models F-Stop still scales the blur, and Blur Radius (in the lens model) limits how far a ring can reach.

---

## Masking

| UI Name | Description |
|---|---|
| **Depth Of Field Use Masking** | Protects areas from the effect with a mask. Masked areas (the mask's R channel) are blended back to the unblurred colour. The global **Enable Masking For All Effects** setting turns masking on as well. Both need the main **Use Masking** switch (on by default) and at least one masked object in the scene. |
| **Depth Of Field Masking Channel** | Which mask (A, B, C or D) the effect uses. The selected mask is bound for the effect, and the shader reads its R channel. |

---

## Clip Region

The DOF has no clip properties of its own. It uses the shared post-processing **Bottom Clip Percent** and **Top Clip Percent**, which apply to all built-in effects.

- The effect is applied only inside the band between the two clips. Pixels outside the band are passed through **unblurred**.
- **Bottom Clip Percent** cuts that much of the view from the bottom, and **Top Clip Percent** from the top. With both at 0 the whole view is processed.
- The empty background has the depth of the far plane, so it is blurred like any distant object.

---

## Noise / Dithering

| UI Name | Default | Description |
|---|---|---|
| **Noise** | On | Jitters the ring step of each pixel by up to ±25 % with a per-pixel hash, which breaks up the regular ring pattern visible at low sample counts. It needs no texture and costs almost nothing. Best left on. |

---

## Debug and Setup Tools

| UI Name | Default | Description |
|---|---|---|
| **Debug Blur Value** | Off | Replaces the output with the computed blur amount in grayscale: white = full blur, black = in focus. Useful to tune the focus values before looking at the bokeh. |
| **Debug Show Focus** | Off | Tints the blurred image: orange where it is in focus or close to it, blue in the transition zone. |
| **Debug Camera Far Dist** | — | Button: checks the far plane of the current pane camera and warns when it is too large for the effect. |
| **Fix Camera Settings** | — | Button: asks which cameras to fix, **Current** (the current pane camera) or **All Conn** (the cameras connected to the post-processing settings, or **every camera in the scene** when none is connected). System cameras are skipped. It sets the far plane to the reset value and turns off the camera's own real-time motion blur, accumulation buffer, anti-aliasing, depth of field and interactive mode. The reset value is 99999.9 unless `Far Plane Reset Value` is set in `PostProcessing.txt`. |
| **Reset DOF** | — | Button: sets the DOF properties back to defaults, then applies the `Depth Of Field` section of `PostProcessing.txt`. Note that it uses Samples = 3 and Ring count = 12, unlike a new post-processing object (4 and 4). |

The depth is linearized with the camera near and far planes, so a very large far plane loses depth precision and the focus gets unstable. Check it with **Debug Camera Far Dist**.

> **Fast Preview**, **Preview Quality** and **Preview Blur Amount** are still shown in the group, but the current effect doesn't use them: changing them has no effect.

---

## Typical Workflows

**Portrait / shallow depth of field**
Set Focal Distance to the subject's distance, Focal Range to 1 – 3, F-Stop to 1.4 – 2.8 and Blur Radius to 5 – 8 (with Ring count 4 that reaches 20 – 32 pixels). Keep Blur Foreground on if there are objects in front of the subject.

**Cinematic background blur only**
Turn Blur Foreground off. Set Focal Distance to the nearest hero object, Focal Range to cover everything you want sharp, and F-Stop to 2.8 – 5.6.

**Follow the camera DOF**
Turn Use Camera DOF Properties on and Legacy Camera Focus Angle off, then animate the camera's Focus Angle and focus distance (or its interest / focus model). Raise Blur Radius if a wide focus angle looks clamped.

**Track an object**
Turn Auto Focus on and press **Create A Focus Object**, or connect any model to Focus Object. For a "focus on what's under the crosshair" look, use Use Focus Point instead.

**Performance**
Samples = 3, Ring count = 3 for preview. Samples = 4, Ring count = 4 is a good balance. Samples = 5+, Ring count = 8+ for final quality, with a smaller Blur Radius so the reach stays the same.
