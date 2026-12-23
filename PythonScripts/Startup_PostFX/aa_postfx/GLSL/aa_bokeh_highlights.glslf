#version 140
// AA Bokeh DOF, highlight pass (Resolution "1/4", feeds aa_bokeh_gather.glslf).
// Keeps the brightest pixel of each block of input pixels under one of its texels, so even a
// one-pixel light survives as a texel for the bokeh sprites. No settings: the threshold is applied
// in the gather pass. The block is measured, not assumed: the plugin sizes a pass relative to the
// pass reading it, so "1/4" under the half-res gather is 1/8 of the frame (8x8 blocks).
// Alpha holds where in the block the light is ((j * n.x + i + 0.5) / 255, from the block's first
// pixel floor(texel * inSize / outSize)), so the gather stamps the sprite on the light itself.
// Exact pixel reads (texelFetch): blocks are rarely a whole number of pixels apart, and filtered
// reads let neighbouring blocks see a spot differently.
// A small light straddling two blocks gave two sprites a few pixels apart (doubled outline). So
// each block also looks at its 5x5-block neighbourhood: when the bright spot there is compact (under
// 2 blocks wide), only the texel holding the spot's centre keeps it, placed on that centre. Larger bright areas keep one sprite per block,
// on the centre of the block's lit pixels and faded by how much of the block is lit (steady while panning),
// flagged in alpha (+128) so the gather draws them flat.
//
// Temporal smoothing (plugin beta_23: historySampler = this pass's previous output). Small glints
// in the aliased render blink from frame to frame, and each blink pops a whole bokeh sprite. The
// brightness of each texel is blended with the previous frame at the same place (reprojected through
// the depth, nearest texel: a bilinear read would spread a light into its neighbours = extra
// sprites), so a blinking glint gives a steady, slightly dimmer sprite and a new light fades in
// over a few frames. Only the highlights are smoothed, not the blurred image: a moving character
// keeps its blur exactly where it is. The position (alpha) is the current one, or the previous
// one while a light fades out. The share is per animation frame, so viewer and render agree.

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;
uniform sampler2D depthSampler;
uniform sampler2D historySampler;
uniform float historyValid;
uniform mat4 historyModelViewProj;
uniform float historyLocalTime;
uniform mat4 invModelViewProj;
uniform float iLocalTime;
uniform float iFrameDuration;

uniform float temporal_slider;   // 0 = off; 100 = keep 90 % of the previous frame per frame

ivec2 gIn;

float lumAt(ivec2 p, out vec3 c)
{
	c = texelFetch(inputSampler, clamp(p, ivec2(0), gIn - 1), 0).rgb;
	return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

void main()
{
	gIn = textureSize(inputSampler, 0);
	vec2 outSize = floor(gl_FragCoord.xy / texCoord + 0.5);   // real size of this pass
	vec2 s = vec2(gIn) / outSize;
	vec2 k = floor(gl_FragCoord.xy);
	ivec2 b0 = ivec2(floor(k * s));          // this block: pixels b0 .. b1 - 1
	ivec2 b1 = ivec2(floor((k + 1.0) * s));
	ivec2 n = clamp(ivec2(ceil(s)), ivec2(1), ivec2(12));
	vec3 c;

	// own block (used for large bright areas): brightest pixel, then the centre of the block's pixels
	// near that brightness. Not the brightest pixel itself: in a clipped (flat white) area that is the
	// first one in scan order, which jumps around the block as an edge moves (flickering comb).
	vec3 best = vec3(0.0);
	float bestLum = -1.0;
	for (int y = b0.y; y < b1.y; ++y)
	for (int x = b0.x; x < b1.x; ++x)
	{
		float lum = lumAt(ivec2(x, y), c);
		if (lum > bestLum) { bestLum = lum; best = c; }
	}
	vec2 blockSum = vec2(0.0);
	float blockCount = 0.0;
	for (int y = b0.y; y < b1.y; ++y)
	for (int x = b0.x; x < b1.x; ++x)
	{
		if (lumAt(ivec2(x, y), c) >= 0.75 * bestLum)
		{
			blockSum += vec2(x, y);
			blockCount += 1.0;
		}
	}
	ivec2 bestAt = ivec2(floor(blockSum / max(blockCount, 1.0) + 0.5)) - b0;
	// a block the area only just reaches fades in with its share of lit pixels, instead of
	// popping in at full strength when one pixel crosses into it
	float coverage = blockCount / float(max((b1.x - b0.x) * (b1.y - b0.y), 1));
	best *= smoothstep(0.0, 0.25, coverage);

	// 5x5-block neighbourhood: brightest pixel, then the spot of pixels near its brightness
	ivec2 w0 = b0 - 2 * n, w1 = b0 + 3 * n;
	vec3 peak = vec3(0.0);
	float peakLum = -1.0;
	for (int y = w0.y; y < w1.y; ++y)
	for (int x = w0.x; x < w1.x; ++x)
	{
		float lum = lumAt(ivec2(x, y), c);
		if (lum > peakLum) { peakLum = lum; peak = c; }
	}
	vec2 sumP = vec2(0.0);
	float count = 0.0;
	ivec2 lo = w1, hi = w0;
	for (int y = w0.y; y < w1.y; ++y)
	for (int x = w0.x; x < w1.x; ++x)
	{
		if (lumAt(ivec2(x, y), c) < 0.75 * peakLum)
			continue;
		sumP += vec2(x, y);
		count += 1.0;
		lo = min(lo, ivec2(x, y));
		hi = max(hi, ivec2(x, y));
	}
	// under 2 blocks wide and clear of the window border: then the block holding its centre sees
	// all of it too, so every block finds the same centre and exactly one keeps it
	bool compact = peakLum > 0.0 && all(lessThan(hi - lo, 2 * n - 1))
	               && all(greaterThan(lo, w0)) && all(lessThan(hi, w1 - 1));
	if (compact)
	{
		ivec2 at = ivec2(floor(sumP / count + 0.5));
		if (any(lessThan(at, b0)) || any(greaterThanEqual(at, b1)))
			best = vec3(0.0);        // the spot belongs to a neighbouring block
		else
		{
			best = peak;
			bestAt = at - b0;
		}
	}
	// + 128: part of a large bright area, which the gather draws flat (no rim or gradient): dozens of
	// outlined sprites along a bright edge (the collar) showed as stripes that crawled while panning.
	// Only when the in-block index leaves room for the flag (blocks up to 128 pixels; 8x8 in practice).
	int code = bestAt.y * n.x + bestAt.x;
	if (!compact && n.x * n.y <= 128)
		code += 128;
	vec4 now = vec4(best, (float(code) + 0.5) / 255.0);
	FragColor = now;
	if (historyValid < 0.5 || temporal_slider <= 0.0)
		return;

	// where this block was in the previous output (depth at the block's own light)
	vec2 at = (vec2(b0 + bestAt) + 0.5) / vec2(gIn);
	float depth = texture(depthSampler, at).x;
	vec4 world = invModelViewProj * vec4(at * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
	world /= world.w;
	vec4 clip = historyModelViewProj * world;
	vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
	if (clip.w <= 0.0 || any(lessThan(uv, vec2(0.0))) || any(greaterThanEqual(uv, vec2(1.0))))
		return;
	vec4 prev = texelFetch(historySampler, ivec2(uv * outSize), 0);

	float keep = 0.009 * clamp(temporal_slider, 0.0, 100.0);
	float frames = max(iLocalTime - historyLocalTime, 0.0) / max(iFrameDuration, 1e-6);
	float share = 1.0 - pow(keep, frames);
	vec3 lumW = vec3(0.2126, 0.7152, 0.0722);
	FragColor.rgb = mix(prev.rgb, now.rgb, share);
	if (dot(now.rgb, lumW) < 0.5 * dot(prev.rgb, lumW))
		FragColor.a = prev.a;    // fading out: keep the light where it was
}
