#version 140
// AA Bokeh DOF, pass 1 of 2 (runs at Resolution 1/2, feeds aa_bokeh_composite.glslf).
//
// Scatter-as-gather depth of field with a bokeh SHAPE image (white shape on black):
// every pixel looks at a grid of neighbours; a neighbour contributes when its own blur disc,
// stamped with the shape image, covers this pixel. So out-of-focus highlights become copies
// of the shape, scaled by their blur. anamorphic > 1 stretches them vertically (anamorphic lens),
// catEye clips them towards the frame edges like a real lens; rim and gradient light the outline and one side.
//
// Highlights: the frame is clipped at white, so a small light spread over a whole bokeh disc
// would vanish. Highlights (from aa_bokeh_highlights.glslf: one texel per block of pixels, each small
// light once, at its own pixel) are therefore drawn as SPRITES: each highlight reaching this pixel stamps the shape at
// the highlight's own brightness, on top of the plain (unboosted) blur. The sprite loop walks
// the highlight texels one by one (not the jittered grid), so no light falls between samples.
//
// Output: rgb = blurred colour, a = how much of it the composite should use.
//
// Focus follows the rendering camera (Post Processing plugin, 2026-10-18 build or later):
// cameraFocusDistance is resolved like the built-in DOF's "Use Camera DOF Properties" (specific
// distance, camera interest or focus model), and cameraFocusAngle is the half-width of the sharp
// zone, as the built-in "Legacy Camera Focus Angle".

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;
uniform sampler2D depthSampler;
uniform sampler2D shapeSampler;   // bokeh shape image
uniform sampler2D highlightSampler; // connect the highlight pass
uniform float cameraFocusDistance;
uniform float cameraFocusAngle;
uniform float zNear;
uniform float zFar;

uniform float blurSize;           // max bokeh radius, pixels at 1080 lines
uniform float aperture;           // how fast blur grows away from the focus (like 1 / F-stop)
uniform float focusRangeScale;    // multiplies the camera FocusAngle (half-width of the sharp zone)
uniform float blurForeground_flag;
uniform float anamorphic;         // bokeh height / width (1 = spherical lens); blurSize is the width
uniform float catEye;             // bokeh clipped towards the frame edges: offset of the clipping disc at the frame side
uniform float catEyeSize;         // clipping disc radius - 1 (0 = as big as the bokeh; > 0 gives long thin slivers at the sides)
uniform float catEyeRound;        // 0 = per axis (top/bottom clip as much as the sides), 1 = by real distance from the centre
uniform float rim;                // brighter outline (soap bubble), 0 = flat
uniform float gradient;           // one side brighter: the side away from the centre horizontally, towards the middle row vertically
uniform float highlightThreshold; // luminance where a pixel starts to count as a light
uniform float highlightGain;      // brightness of the highlight bokeh sprites
uniform int quality;              // grid half-size: (2q+1)^2 samples
uniform float debugView_flag;     // show the blur: red in front of the focus, green behind

// Full-resolution size, read from the input image. Not iResolution: since the 2026-10 plugin that is
// this pass's own (half) size, before it was the view size. Works with both.
vec2 gFullRes;
float gFocus;
float gRange;

float linearDepth(vec2 uv)
{
	float z = texture(depthSampler, uv).x * 2.0 - 1.0;
	return (2.0 * zNear * zFar) / (zNear + zFar - z * (zFar - zNear));
}

// signed blur radius in pixels: < 0 in front of the focus, > 0 behind
float coc(float depth)
{
	float delta = depth - gFocus;
	float out_ = max(abs(delta) - gRange, 0.0) / max(depth, 1e-3);
	float r = blurSize * (gFullRes.y / 1080.0) * clamp(out_ * aperture, 0.0, 1.0);
	if (delta < 0.0)
		r = (blurForeground_flag > 0.5) ? -r : 0.0;
	return r;
}

// bokeh shape at rel (-1..1 inside the disc), for a disc at frame position edge (-1..1).
// detail 0 draws it flat (cat's eye clipping kept, no rim or gradient): sprites of a large bright area
float bokehShape(vec2 rel, vec2 edge, float detail)
{
	float rimD = rim * detail;
	float gradientD = gradient * detail;
	float s = texture(shapeSampler, rel * 0.5 + 0.5).r;
	vec2 clipAt = catEye * mix(edge, edge * vec2(1.0, gFullRes.y / gFullRes.x), clamp(catEyeRound, 0.0, 1.0));
	float d = length(rel - clipAt) / (1.0 + max(catEyeSize, 0.0));
	s *= 1.0 - smoothstep(0.9, 1.0, d);
	// distance to the outline of the clipped shape, roughly: 1 on either circle's edge
	s *= 1.0 + rimD * (1.0 - smoothstep(0.0, 0.2, min(1.0 - length(rel), (1.0 - d) * (1.0 + max(catEyeSize, 0.0)))));  // thin outline round the clipped shape
	s *= max(1.0 + gradientD * dot(rel, vec2(edge.x, -edge.y)), 0.0);
	return s;
}

float hash(vec2 p)
{
	return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

void main()
{
	gFullRes = vec2(textureSize(inputSampler, 0));
	gFocus = cameraFocusDistance;
	gRange = cameraFocusAngle * focusRangeScale;

	float depthC = linearDepth(texCoord);
	float cocC = coc(depthC);
	float maxR = blurSize * (gFullRes.y / 1080.0);
	vec2 squeeze = vec2(1.0, max(anamorphic, 0.01));
	vec2 edge = (texCoord - 0.5) * 2.0;               // -1..1 position in frame, for the cat's eye
	int q = clamp(quality, 1, 12);
	float jitter = 0.25 * (hash(texCoord * gFullRes) - 0.5);

	vec3 sum = vec3(0.0);
	vec3 sprite = vec3(0.0);
	float wSum = 0.0;
	float fgSum = 0.0;

	for (int j = -q; j <= q; ++j)
	for (int i = -q; i <= q; ++i)
	{
		vec2 o = (vec2(i, j) + jitter) / float(q);          // kernel space, -1..1
		vec2 offsetPx = o * maxR * squeeze;
		vec2 uv = texCoord + offsetPx / gFullRes;

		float depthT = linearDepth(uv);
		float r = abs(coc(depthT));
		if (depthT > depthC)
			r = min(r, abs(cocC));        // a background disc never covers a nearer pixel

		// where this pixel sits inside the neighbour's disc, in shape space
		vec2 rel = -o * maxR / max(r, 0.5);
		if (max(abs(rel.x), abs(rel.y)) > 1.0)
			continue;
		float shape = bokehShape(rel, edge, 1.0);
		float w = shape / max(r * r, 1.0);   // a wide disc spreads its light thin

		vec3 c = texture(inputSampler, uv).rgb;

		sum += c * w;
		wSum += w;
		if (depthT < depthC && r > abs(cocC))
			fgSum += w;                   // blurred foreground spilling over this pixel
	}

	if (debugView_flag > 0.5)
	{
		float b = clamp(abs(cocC) / max(maxR, 1e-3), 0.0, 1.0);
		FragColor = vec4(cocC < 0.0 ? b : 0.0, cocC > 0.0 ? b : 0.0, 0.0, 1.0);
		return;
	}

	// highlight sprites, one highlight texel (one block of pixels) at a time. Exact texels from the pass's real
	// size: its size is rarely exactly full / 4, and a filtered read between texels halved the lights.
	vec2 px = texCoord * gFullRes;
	ivec2 hSize = textureSize(highlightSampler, 0);
	vec2 texelPx = gFullRes / vec2(hSize);
	vec2 cell = floor(texCoord * vec2(hSize));
	ivec2 block = clamp(ivec2(ceil(gFullRes / vec2(hSize))), ivec2(1), ivec2(12));   // as in the highlight pass
	ivec2 reach = ivec2(min(ceil(maxR * squeeze / texelPx), vec2(16.0)));
	for (int ty = -reach.y; ty <= reach.y; ++ty)
	for (int tx = -reach.x; tx <= reach.x; ++tx)
	{
		ivec2 t = ivec2(cell) + ivec2(tx, ty);
		if (t.x < 0 || t.y < 0 || t.x >= hSize.x || t.y >= hSize.y)
			continue;
		vec4 hA = texelFetch(highlightSampler, t, 0);
		vec3 h = hA.rgb;
		// the light's own pixel, from the block's first pixel (alpha, from the highlight pass)
		int idx = int(hA.a * 255.0);
		// >= 128: part of a large bright area (flag from the highlight pass), drawn flat
		bool area = idx >= 128 && block.x * block.y <= 128;
		if (area)
			idx -= 128;
		vec2 tPx = floor(vec2(t) * texelPx) + vec2(idx % block.x, idx / block.x) + 0.5;
		vec2 tUV = tPx / gFullRes;
		float hl = smoothstep(highlightThreshold, 1.0, dot(h, vec3(0.2126, 0.7152, 0.0722)));
		if (hl <= 0.0)
			continue;
		float depthT = linearDepth(tUV);
		float r = abs(coc(depthT));
		if (depthT > depthC)
			r = min(r, abs(cocC));
		vec2 rel = (px - tPx) / (max(r, 0.5) * squeeze);
		if (max(abs(rel.x), abs(rel.y)) > 1.0)
			continue;
		float shape = bokehShape(rel, edge, area ? 0.0 : 1.0);
		sprite = max(sprite, h * hl * shape);
	}

	vec3 blurred = (wSum > 0.0) ? sum / wSum : texture(inputSampler, texCoord).rgb;
	float useBlur = max(smoothstep(0.5, 2.0, abs(cocC)), (wSum > 0.0) ? fgSum / wSum : 0.0);
	blurred += highlightGain * sprite * smoothstep(0.5, 2.0, abs(cocC));
	FragColor = vec4(min(blurred, vec3(1.0)), useBlur);
}
