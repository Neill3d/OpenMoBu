# OpenMoBu Post Processing — System Uniforms Reference

A guide for writing shaders for the **User Effect** and the **Texture User Effect**.

---

## How system uniforms work

- A **system uniform** is a uniform with one of the reserved names below. The plugin fills it automatically for every pass, and it does **not** become a property in the UI.
- Declare it with **exactly** the name and type in the tables. If the type doesn't match, the uniform is skipped: it keeps the shader's default value, and the effect Status shows a warning. A `bool` is accepted where a `float` is expected.
- A system uniform that the shader declares but never uses is stripped by the compiler. That's fine: the plugin only fills uniforms that are active.
- Everything else you declare becomes a user property (see [User properties](#user-properties-not-system-uniforms)).
- Matrices are OpenGL column-major, so use them like `projection * modelView * vec4(p, 1.0)`.

### Shader skeleton

The default vertex shader (`GLSL/simple130.glslv`) draws a full-screen quad and passes `texCoord` in the 0..1 range.

```glsl
#version 140

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;   // system: the effect input image
uniform vec2      texelSize;      // system: 1 / render target size
uniform float     iTime;          // system: seconds

uniform float     strength_slider; // user property: a 0..100 slider

void main(void)
{
    vec4 color = texture(inputSampler, texCoord);
    FragColor = vec4(color.rgb * (0.01 * strength_slider), color.a);
}
```

Optional text insertions are lines that the loader replaces with a snippet from the `GLSL` folder. The whole line is replaced, so anything after the keyword on that line is dropped. Line endings (LF or CRLF) don't matter:
- `// INSERT: HEADER` inserts `insert_header.glslf`: `#version 140`, `texCoord`, `fragColor`, `inputSampler`, `maskSampler`, `useMasking`, `upperClip`, `lowerClip`.
- `// INSERT: APPLY_IMAGE_CROP` inserts `insert_image_crop.glslf`: it returns the input color outside the clip range.
- `// INSERT: APPLY_MASKING` inserts `insert_masking.glslf`: it mixes the result back to the input by the mask.

### ShaderToy compatibility

With the effect's **ShaderToy Compatibility** property on, the fragment shader is wrapped:
- **Before your code:** the header declares `#version 140`, `uniform vec2 iResolution`, `uniform float iTime`, `uniform sampler2D iChannel0`, `in vec2 texCoord` and `out vec4 FragColor`.
- **After your code:** `main()` calls `mainImage(FragColor, texCoord * iResolution)`.

So you write only `void mainImage(out vec4 fragColor, in vec2 fragCoord)` and use `iResolution`, `iTime` and `iChannel0` as in ShaderToy. Note that `iResolution` is a `vec2` here, not a `vec3` as in ShaderToy.

---

## Input textures (`sampler2D`)

| Name | Slot | Content | Notes |
|---|---|---|---|
| `inputSampler` | 0 | The effect input image (the result of the previous effect in the chain, or the scene). | |
| `iChannel0` | 0 | Same as `inputSampler`. | ShaderToy naming. |
| `depthSampler` | 1 | Scene depth buffer, non-linear (window-space depth, 0..1). | Bound only when an effect in the chain uses it. |
| `linearDepthSampler` | 2 | Linear depth: positive camera-space distance in scene units (`.r`). | Produced only when an effect in the chain uses it. It can be half resolution. |
| `normalSampler` | 3 | World-space normals. | **Not produced yet**, so don't rely on it. |
| `maskSampler` | 4 | The mask channel selected for the effect. `.r` is the mask coverage, `.g` is a value per model (see [Masks](#masks)). | Use it together with `useMasking`. |
| `historySampler` | 5 | The effect's own output of its previous draw. | Kept only when the shader reads it. See [History of the effect output](#history-of-the-effect-output). |

Texture properties of the shader (`sampler2D` user properties) are bound from slot 6 on.

In the **Texture User Effect** there is no scene render pass, so `depthSampler`, `linearDepthSampler`, `normalSampler` and `maskSampler` aren't available. It has no effect history either, so `historySampler` isn't available. The texture reports them as unsupported.

The Texture User Effect also works without an input layer. Its first layer is the `inputSampler` image. With no layer connected, `inputSampler` is a blank image filled with the texture's **Background Color**, and the texture size is **Blank Width** × **Blank Height** (1024 × 1024 by default).

---

## Masking and clipping (`float`)

These come from the effect's masking and clipping settings.

| Name | Range | Meaning |
|---|---|---|
| `useMasking` | 0 or 1 | 1 when the effect's **Use Masking** is on, or when the post-processing settings have **Enable Masking For All Effects** on. |
| `upperClip` | 0..1 | Lower edge of the processed band, in `texCoord.y` space. |
| `lowerClip` | 0..1 | Upper edge of the processed band, in `texCoord.y` space. |

Typical use:

```glsl
if (texCoord.y < upperClip || texCoord.y > lowerClip)
{
    FragColor = texture(inputSampler, texCoord); // outside the band: pass the input through
    return;
}
...
if (useMasking > 0.0)
{
    float mask = texture(maskSampler, texCoord).r;
    FragColor.rgb = mix(FragColor.rgb, texture(inputSampler, texCoord).rgb, mask * useMasking);
}
```

- For built-in effects, the clip values come from the post-processing settings: `upperClip` = **Bottom Clip Percent** / 100, and `lowerClip` = 1 − **Top Clip Percent** / 100.
- User effects have no clip properties of their own, so they get `upperClip = 0` and `lowerClip = 1`, which means no clipping.

### Masks

Models get into a mask through an **FX Masking** shader, with **Mask A**…**Mask D** on to pick the masks. The post-processing setting **Use Masking** must be on.

**Which mask an effect reads:**
- A user effect with **Use Masking** on reads its own **Masking Channel**. That also applies to a user effect connected as a source of another effect, which reads its own channel and not the channel of the effect it feeds.
- An effect with **Use Masking** off reads the **Global Masking Channel**.
- A mask is drawn only when an active effect in the chain, or one of its sources, uses it. **Enable Masking For All Effects** makes the global channel used as well.

**What the mask holds:**

| Channel | Content |
|---|---|
| `.r` | Coverage: 1 on the masked models, 0 elsewhere (the other way round with **Invert Mask**). **Use Rim For Mask**, **Blur Mask** and **Mix With** work on it. |
| `.g` | A value per model: the model's first material **Emissive Factor** / 4, clamped to 0..1. It's read at evaluation, so animated emissive is followed in file renders too. It's 0 where there's no model, and 0 for **Occlusion Render** models. **Mix With** doesn't change it. |

Read the emissive back as `texture(maskSampler, uv).g * 4.0`. The mask is 8 bits per channel, so emissive above 4 is clipped, and the step is about 0.016.

**Depth test.** With **Mask X Depth Test** on, masked models are tested against the scene depth. A model behind other geometry doesn't mark its pixels, and where masked models overlap, the front one wins. **Mask X Depth Bias** is a tolerance in scene units (1 by default). Raise it if a model's own surface flickers in the mask. Depth Test is off by default. With it off, models are drawn without any depth test, so a masked model behind a wall still marks the wall's pixels, and where models overlap, the one drawn last sets `.g`.

**A model whose only shader is FX Masking isn't drawn in the scene.** FX Masking draws nothing in the normal render; the model is only drawn into the mask. To keep the model visible, add another shader to it as well, for example **Default Shader**.

Example, a glow by each model's emissive:

```glsl
vec4 mask = texture(maskSampler, texCoord);
float emissive = mask.g * 4.0;
FragColor.rgb = texture(inputSampler, texCoord).rgb * emissive * mask.r * useMasking;
```

---

## Resolution (`vec2`)

| Name | Value |
|---|---|
| `gResolution` | Render target size in pixels, for example `(1920, 1080)`. |
| `iResolution` | Same as `gResolution` (ShaderToy naming, `vec2`). |
| `uInvResolution` | `1.0 / resolution`. |
| `texelSize` | `1.0 / resolution`. |

These describe the **render target** of the effect. That is smaller than the viewport when the effect runs downscaled (the user effect **Resolution** property set to 1/2 or 1/4) or renders into an internal buffer. For sampling neighbouring pixels of the input, use `texelSize`.

---

## Time (`float`, `vec4`)

| Name | Type | Value |
|---|---|---|
| `iTime` | `float` | System time in seconds. In the effects chain it counts from the moment the post-processing context started; in the Texture User Effect it is MotionBuilder's system time. **Not** the timeline time: it keeps running when playback is stopped. |
| `iLocalTime` | `float` | Playback (timeline) time in seconds. It stops when playback stops, follows scrubbing, and in a file render it is the time of the rendered frame. Use it for animation that must be repeatable. |
| `iFrameDuration` | `float` | Length of one animation frame at the scene frame rate, in seconds (for example `1/30`). `prevFrameModelViewProj` is this much time back. |
| `iDate` | `vec4` | Local date and time: `(year, month 1..12, day 1..31, seconds since midnight)`. |

---

## Passes (`int`)

| Name | Type | Value |
|---|---|---|
| `iPass` | `int` | Index of the current pass, `0 .. iPassCount - 1`. |
| `iPassCount` | `int` | Number of passes of the effect. |

The user effect runs its shader **Number Of Passes** times (1..64) per frame:
- **Chained passes.** Each pass draws on top of the previous one. `inputSampler` is the effect input in pass 0, and the result of the previous pass in later passes. Only the last pass writes into the effect output.
- **Two ways to set the count:**
  - **Without a list slot,** you set **Number Of Passes** yourself, and the shader uses `iPass` to do something different in each pass.
  - **With a list slot** (see [List slots](#list-slots-one-pass-per-object)), there is one pass per connected object. **Number Of Passes** then shows that count and is read-only. When the list slot goes away, your own value comes back.

Example (a blur that grows wider with every pass):

```glsl
uniform sampler2D inputSampler;
uniform vec2 texelSize;
uniform int  iPass;

void main(void)
{
    vec2 offset = texelSize * float(iPass + 1);
    vec4 sum = texture(inputSampler, texCoord + vec2( offset.x, 0.0))
             + texture(inputSampler, texCoord + vec2(-offset.x, 0.0))
             + texture(inputSampler, texCoord + vec2(0.0,  offset.y))
             + texture(inputSampler, texCoord + vec2(0.0, -offset.y));
    FragColor = sum * 0.25;
}
```

---

## Camera

All values are for the camera of the processed view, evaluated for the current frame. In a file render, every frame is evaluated right before it is rendered.

### Position and matrices

| Name | Type | Value |
|---|---|---|
| `cameraPosition` | `vec3` | World-space camera position. |
| `modelView` | `mat4` | Camera view matrix (world → camera space; the camera looks down −Z). |
| `projection` | `mat4` | Camera projection matrix. |
| `modelViewProj` | `mat4` | `projection * modelView`. |
| `invModelViewProj` | `mat4` | Inverse of `modelViewProj` (clip space → world space). |
| `prevFrameModelViewProj` | `mat4` | `modelViewProj` of the camera one animation frame earlier, for motion vectors. It replaces `prevModelViewProj` of beta_22; a shader with the old name gets a warning in Status and no value. To reproject `historySampler`, use `historyModelViewProj` instead (see [History of the effect output](#history-of-the-effect-output)). In real-time playback the viewer draws at its own rate, so the matrix is interpolated between the drawn frames around that time; the motion always covers one frame, however often the viewer draws. It equals `modelViewProj` (no motion) on the first frame, after a camera switch, and when time jumps (more than 3 frames forward, or any step back), and covers less than a frame during the first frame after that. A redraw of the same time keeps it. |
| `zNear` | `float` | Camera **Near Plane** distance, in scene units. |
| `zFar` | `float` | Camera **Far Plane** distance, in scene units. |
| `cameraIsOrtho` | `float` | 1 for an orthogonal camera, 0 for a perspective one. |

### Lens and focus

| Name | Type | Value |
|---|---|---|
| `cameraFocusDistance` | `float` | Focus distance in scene units, resolved from the camera's **Focus Distance Source**: **Camera Interest** gives the view depth of the interest, **Focus Model** gives the view depth of that model, otherwise **Focus Specific Distance**. It's the same value DOF uses with *Use Camera DOF Properties*. |
| `cameraFocusAngle` | `float` | Camera **Focus Angle**, in degrees. |
| `cameraFocalLength` | `float` | Camera **Focal Length**, in mm. |
| `cameraFov` | `float` | Camera **Field Of View** property, in degrees. Whether it is horizontal or vertical follows the camera's aperture mode. |
| `cameraFocalLengthPx` | `float` | Focal length in pixels of the **viewport height** (`0.5 * viewHeight * projection[1][1]`), 0 for an orthogonal camera. |

### Without a scene camera

The **Texture User Effect** has no scene camera. It gets identity matrices, a camera position at the origin, `zNear = 1` and `zFar = 1000`, and all lens values set to 0.

### Examples

```glsl
uniform sampler2D depthSampler;
uniform sampler2D linearDepthSampler;
uniform mat4  invModelViewProj;
uniform float zNear, zFar;
uniform float cameraFocusDistance;

// world position of a pixel from the depth buffer
vec3 WorldPosition(vec2 uv)
{
    float d = texture(depthSampler, uv).r;
    vec4 clip = vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
    vec4 world = invModelViewProj * clip;
    return world.xyz / world.w;
}

// linear depth from the depth buffer (perspective camera), the same value as linearDepthSampler
float LinearDepth(vec2 uv)
{
    float d = texture(depthSampler, uv).r;
    return zNear * zFar / (zFar - d * (zFar - zNear));
}

// 0 at the focus distance, growing with the distance from it
float DefocusAmount(vec2 uv)
{
    return abs(texture(linearDepthSampler, uv).r - cameraFocusDistance) / max(cameraFocusDistance, 0.0001);
}
```

---

## History of the effect output

A user effect can read **its own output from its previous draw**. With a reprojection, that is enough for a temporal accumulation (TAA-style): a pixel that flickers from frame to frame gets steady.

| Name | Type | Value |
|---|---|---|
| `historySampler` | `sampler2D` | The effect's own final output (after its last pass) of its previous draw, at the same size as the effect's buffer. |
| `historyValid` | `float` (or `bool`) | 1 when the history can be used, 0 otherwise (see below). |
| `historyModelViewProj` | `mat4` | `modelViewProj` of the camera the history was drawn with. Use it to find where a pixel was in `historySampler`. |
| `historyLocalTime` | `float` | Playback time of the history, in seconds. |

- **Only when the shader reads it.** The plugin keeps a history only for an effect whose shader (the selected variation) reads `historySampler`. A declared but unused sampler is stripped by the compiler, and then there is no history. Other effects render as before. A history costs two buffers of the effect's size and one copy per draw.
- **One history per place.** An effect drawn in the effects chain and an effect connected to a `sampler2D` property of another effect each have their own history. An effect used by two other effects has two.
- **The viewer and a file render are separate.** A file render keeps its own history and follows the rendered frames: frame n reads frame n−1.
- **Released when unused.** When the effect is switched off or its shader stops reading `historySampler`, the history is released after a few frames. A new one starts with `historyValid = 0`.
- **Not in the Texture User Effect.**

### When the history is not valid

`historyValid` is 0, and `historyModelViewProj` and `historyLocalTime` are the current values, when:
- it is the first draw, or the buffer is new: the effect was resized, its **Resolution** or **Buffer Format** changed;
- the shader was loaded again (**Reload Shader**, a context change), or another variation is selected;
- the scene changed (file new, open, merge), the pane camera or the post process object changed;
- a file render started or ended;
- playback time went back (scrubbing back, a playback loop), or forward by more than 3 frames (a jump).

It stays valid for a step forward of a part of a frame up to 3 frames, and for a redraw of the same time, also when the camera moves during a pause. The viewer draws at its own rate: in real-time playback that is often several draws per animation frame, or a dropped frame.

### Two kinds of "previous"

| | `prevFrameModelViewProj` | `historyModelViewProj` |
|---|---|---|
| Is | the camera one animation frame back | the camera of the draw that is in `historySampler` |
| Time back | always one frame (`iFrameDuration`) | the time since the previous draw (`iLocalTime - historyLocalTime`), often a part of a frame in the viewer |
| Use | motion vectors, motion blur | reprojection of the history |

In a file render that renders every frame they are the same matrix. In the viewer they differ, so reproject the history with `historyModelViewProj` only.

### Blend per animation frame

A blend of a fixed share per draw (`mix(previous, current, 0.15)`) smooths over more time when the viewer draws slower, so the viewer and a file render look different. Scale the share by the time step instead, then it is a share per animation frame, and a redraw of the same time doesn't change the history:

```glsl
float frames = max(iLocalTime - historyLocalTime, 0.0) / max(iFrameDuration, 1e-6);
float alpha = 1.0 - pow(1.0 - 0.15, frames);   // 15% of the current frame per animation frame
FragColor = mix(previous, current, alpha);
```

### Buffer Format

The user effect property **Buffer Format** (RGBA8 or RGBA16F) sets the pixel format of the history, of the effect's output when it is connected to another effect, and of its intermediate passes. A history blended at 10–20 % per frame loses its low bits in RGBA8, which gives banding and ghost trails; use RGBA16F for it. An effect drawn in the effects chain still writes into the chain buffer (RGBA8), its history keeps the selected format.

### Example

`MB_Scenes/GLSL/test_history.glslf` is a complete temporal accumulation. The main part:

```glsl
uniform sampler2D inputSampler;
uniform sampler2D depthSampler;
uniform sampler2D historySampler;
uniform float historyValid;
uniform mat4 historyModelViewProj;
uniform float historyLocalTime;
uniform mat4 invModelViewProj;
uniform float iLocalTime;
uniform float iFrameDuration;

void main(void)
{
    vec4 current = texture(inputSampler, texCoord);
    if (historyValid < 0.5)
    {
        FragColor = current;
        return;
    }

    // where this pixel was in the history
    float z = texture(depthSampler, texCoord).x * 2.0 - 1.0;
    vec4 world = invModelViewProj * vec4(texCoord * 2.0 - 1.0, z, 1.0);
    world /= world.w;
    vec4 historyClip = historyModelViewProj * world;
    vec2 historyUV = historyClip.xy / historyClip.w * 0.5 + 0.5;
    bool inside = historyClip.w > 0.0
        && all(greaterThanEqual(historyUV, vec2(0.0))) && all(lessThanEqual(historyUV, vec2(1.0)));

    // clamp the history to the current 3x3 neighbourhood, so moving objects don't leave ghosts
    vec2 texel = 1.0 / vec2(textureSize(inputSampler, 0));
    vec4 lo = current, hi = current;
    for (int y = -1; y <= 1; ++y)
    for (int x = -1; x <= 1; ++x)
    {
        vec4 c = texture(inputSampler, texCoord + vec2(x, y) * texel);
        lo = min(lo, c);
        hi = max(hi, c);
    }
    vec4 previous = clamp(texture(historySampler, historyUV), lo, hi);

    float frames = max(iLocalTime - historyLocalTime, 0.0) / max(iFrameDuration, 1e-6);
    float alpha = 1.0 - pow(1.0 - 0.15, frames);
    FragColor = inside ? mix(previous, current, alpha) : current;
}
```

---

## User properties (not system uniforms)

Any other active uniform becomes a property of the user effect object.

- **Supported types:** `float`, `int`, `bool`, `vec2`, `vec3`, `vec4`, `sampler2D`. Other types (`samplerCube`, `ivec*`, `mat3`, `mat4`, …) and arrays are skipped with a warning in Status.
- **Name postfixes**, which are removed from the property name:

  | Postfix | Uniform type | Property |
  |---|---|---|
  | `_slider` | `float` | Number with a 0..100 range. |
  | `_flag` | `float` or `bool` | Checkbox. A `float` uniform still receives 0.0 or 1.0. |
  | `_color` | `vec3` / `vec4` | RGB / RGBA color picker. |
  | `_wstoss` | `vec2` | A world-space `vec3` property, converted into a screen-space `vec2`. |

  Any `bool` uniform is a checkbox, with or without `_flag`.
- **`sampler2D`** is an object property: connect a texture, or another user effect to use its result.
- **`vec3 <name>_object`** is an object slot: connect a scene object (see [Object slots](#object-slots)).
- **`vec3 <name>_objects`** is a list slot: connect several scene objects, one pass per object (see [List slots](#list-slots-one-pass-per-object)).
- **A uniform that disappears** (removed, or stripped by the compiler because it's unused) keeps its property, together with its value and animation. Status shows the number of unused properties, and **Remove Unused Properties** deletes them.
- **Names are reserved:** a uniform can't have the name of one of the effect object's own properties (for example `Active` or `Resolution`). Such a uniform is skipped with a warning.

---

## Object slots

An object slot lets a shader follow a scene object, such as a light, a null or a mesh, the way the lens flare follows its **Flare Light**.

```glsl
uniform vec3  sun_object;            // world position of the connected object -> creates the "sun" slot
uniform vec3  sun_object_color;      // light colour, white for a non-light
uniform float sun_object_intensity;  // light intensity, 1.0 for MotionBuilder's default 100
uniform vec3  sun_object_screen;     // (u, v, view depth) of the object on screen
uniform float sun_object_connected;  // 1 when an object is connected, 0 otherwise
```

- **The slot.** `uniform vec3 <name>_object;` creates one property, **<name>**, on the user effect. It's an object slot that takes a single model: drag a light, a null or any other model onto it from the Navigator or the Schematic view.
- **Companion uniforms.** Uniforms named `<name>_object_<field>` don't create properties of their own; they are filled from the slot **<name>**. Declare only the ones the shader needs. The slot is created even when the shader uses only companions.

  | Uniform | Type | Value |
  |---|---|---|
  | `<name>_object` | `vec3` | World position of the object. |
  | `<name>_object_color` | `vec3` | The light's **Diffuse Color**; white for a non-light. |
  | `<name>_object_intensity` | `float` | The light's **Intensity** / 100, so the default light gives 1.0; 1.0 for a non-light. |
  | `<name>_object_screen` | `vec3` | Screen position `(u, v)` in 0..1 and view depth in scene units. The depth is negative when the object is behind the camera. |
  | `<name>_object_connected` | `float` or `bool` | 1 when an object is connected, 0 otherwise. |

- **Nothing connected:** position, screen and connected are 0, while colour is white and intensity is 1. Multiply by `<name>_object_connected` to fade the effect out.
- **Every frame:** the values are evaluated for the current frame, so an animated object is followed without delay, including in a file render.
- **Wrong type:** a companion declared with the wrong type (for example `vec4 <name>_object_color`) is skipped with a warning in Status.
- **Unknown fields:** an unknown field after `_object_` (for example `float my_object_scale`) is an ordinary property.
- **Several objects:** use one slot per object (`sun_object`, `moon_object`, …), or a [list slot](#list-slots-one-pass-per-object) that handles one object per pass. Arrays aren't supported.
- **Texture User Effect:** there is no camera, so `<name>_object_screen` is always 0. The other values work.
- **Removed uniforms:** like other properties, a slot whose uniforms are removed keeps its connection and counts as unused, until you press **Remove Unused Properties**.

Example (a glow at the object on screen):

```glsl
uniform sampler2D inputSampler;
uniform vec2  gResolution;
uniform vec3  sun_object_screen;
uniform vec3  sun_object_color;
uniform float sun_object_intensity;
uniform float sun_object_connected;

void main(void)
{
    vec4 color = texture(inputSampler, texCoord);
    vec2 delta = (texCoord - sun_object_screen.xy) * vec2(gResolution.x / gResolution.y, 1.0);
    float glow = 1.0 - smoothstep(0.0, 0.2, length(delta));
    float visible = sun_object_connected * step(0.0, sun_object_screen.z);
    FragColor = vec4(color.rgb + sun_object_color * sun_object_intensity * glow * visible, color.a);
}
```

### List slots (one pass per object)

A list slot takes any number of objects and runs the shader once per object, such as a flare for every light.

```glsl
uniform vec3  light_objects;            // creates the "light" list slot
uniform vec3  light_objects_color;      // the same companions as a single slot, named <name>_objects_<field>
uniform float light_objects_intensity;
uniform vec3  light_objects_screen;
uniform float light_objects_connected;
```

- **The slot.** `uniform vec3 <name>_objects;` creates the property **<name>**, which accepts several models.
- **Companion uniforms** are named `<name>_objects_<field>` and have the same fields and types as a single slot (`_color`, `_intensity`, `_screen`, `_connected`). The slot is created even when the shader uses only companions.
- **One pass per object.** In pass `iPass`, the slot and its companions get the values of object number `iPass` in the list. The number of passes is the number of connected objects (at most 64), and **Number Of Passes** shows that count (see [Passes](#passes-int)).
- **Nothing connected:** there is still one pass. It gets the values of an empty slot (`connected` is 0, colour white, intensity 1), so multiply by `<name>_objects_connected` to draw nothing.
- **Draw on top of the input.** Each pass gets the result of the previous one in `inputSampler`, so add the object's contribution to it rather than replace it.
- **Several list slots** share the passes: in pass `iPass` each of them gives its object number `iPass`, and the longest list sets the number of passes. A shorter list gives empty-slot values in the extra passes.
- **Single or list, not both.** Declare a name either as `<name>_object…` or as `<name>_objects…`. A shader that mixes the two forms for the same name gets a warning in Status.
- **No passes of your own:** a list slot takes over **Number Of Passes**.

Example (a glow at every connected light):

```glsl
uniform sampler2D inputSampler;
uniform vec2  gResolution;
uniform vec3  light_objects_screen;
uniform vec3  light_objects_color;
uniform float light_objects_intensity;
uniform float light_objects_connected;

void main(void)
{
    vec4 color = texture(inputSampler, texCoord); // includes the glows of the previous lights
    vec2 delta = (texCoord - light_objects_screen.xy) * vec2(gResolution.x / gResolution.y, 1.0);
    float glow = 1.0 - smoothstep(0.0, 0.2, length(delta));
    float visible = light_objects_connected * step(0.0, light_objects_screen.z);
    FragColor = vec4(color.rgb + light_objects_color * light_objects_intensity * glow * visible, color.a);
}
```

The `MB_Scenes/GLSL/lensflare*.glslf` samples port the built-in Lens Flare, with a list slot for its lights.

---

## Shader variations

A user effect can switch between several versions of its fragment shader, like the **Flare Type** of the built-in Lens Flare.

- **Files.** A variation is a file next to the fragment shader, named `<shader>_<name>.<ext>`. For example, `tone.glslf` has the variations `tone_sepia.glslf` and `tone_posterize.glslf`. The extension must be the same, and the vertex shader is shared.
- **Turn it on.** Check **Use Variations** on the effect, then press **Reload Shader**. The files are looked up on every reload.
- **Select.** The **Variation** property lists the base shader first, then the variations. It isn't animatable: a variation is chosen for the whole scene, not per frame.
- **Saved order.** **Variation Names** stores the order of the variations in the scene. A new file is added at the end, so adding a file doesn't change the variation that is selected.
- **Missing or broken files.** A variation that is missing or fails to compile is shown as `<name> (failed)` and in Status. Selecting it renders the base shader instead.
- **Own uniforms.** Every variation has its own uniforms, and so its own properties. Properties that only other variations use are hidden while they aren't selected. They keep their values and connections, and they don't count as unused.
- **Same name, same type.** When two variations declare a uniform with the same name, use the same type in both. Otherwise only the first one gets a property, and Status shows a warning.
- **Remove Unused Properties** is refused while a variation fails, since its properties can't be checked.
- **System uniforms**, object slots, list slots and passes work the same way in every variation.
