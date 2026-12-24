#version 140
// AA flare core: shared by every AA flare type. make_flares.py puts it in front of each type in
// GLSL/src/ and writes GLSL/aa_flare_<type>.glslf (user effects have no #include). Edit here, not
// in the generated files.
//
// Any number of lights per effect, from the "flareLight" list slot (Post Processing plugin, OpenMoBu 2027.0 or
// later): the plugin runs the shader once per connected light (iPass), each pass reading the previous
// one in inputSampler, so every type adds its light on top of the input and never replaces it.
// The light can be outside the frame: the slot gives its projected position anyway.
// Scenes saved with the old single "flareLight" slot keep their light and upgrade on load.
//
// Units, the same in every type:
//   sizes      frame heights (1.0 = frame height)
//   edge units 0 at the frame centre, 1 on the frame edge, 2 = as far outside as the edge is
//              from the centre (per axis, so a 2.39 frame is 1 unit wide on each side)

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;
uniform sampler2D linearDepthSampler;   // camera-space depth, same units as flareLight screen.z
uniform vec2 iResolution;

uniform float intensity_slider;         // master level, 100 = as designed
uniform vec3 tint_color;
uniform float occlusion_flag;           // hide the flare when scene geometry covers the light
uniform float occlusionSize;            // area tested around the light, frame heights

// lens glass texture (dust, smudges, scratches), fixed on the lens: it only shows where flare light
// passes, like a dusty lens. Connect a texture to glassSampler (textures/glass_*.png)
uniform sampler2D glassSampler;
uniform float glassAmount;              // 0 clean glass, 1 full dirt
uniform float glassGain;                // brightness of the texture where it is lit
// smudges on the lens, multiplied over the flare light (glass_smudgy.png): every shape passes under them, so nothing
// stays perfectly even. smudgeAmount 0 off, 1 full; smudgeGain scales the image (dark textures need ~2).
uniform sampler2D smudgeSampler;
uniform float smudgeAmount;
uniform float smudgeGain;

// white-hot: light brighter than hotKnee in any channel spills into the others, like a clipping sensor, so
// hot centres turn white while the dimmer edges keep their colour. whiteHot 0 off, 1 full; hotKnee 1 = only
// what would clip, 0.5 = whiter cores (also whitens anything half as bright, keep it for core layers).
uniform float whiteHot;
uniform float hotKnee;

// lens distortion of the flare shapes (not the image): > 0 pincushion, < 0 barrel. Shapes are drawn
// straight in undistorted space, so with distortion > 0 a streak above the centre bends into a U fixed on
// the lens, a vertical spike leans away from the centre and the core stretches sideways near the edges
// (Laowa Nanomorph: 0.14). Timing (f.edge) and occlusion keep the real light position.
uniform float distortion;

// fine radial streaks from the light over the whole flare (Hawk Class-X: rays 0.15, rayCount 1500):
// rays 0 off, 1 = light varies from 0 to twice as bright around the light. rayCount = streaks per turn.
uniform float rays;
uniform float rayCount;

// list slot "flareLight", filled by the plugin with the light of the current pass
uniform vec3 flareLight_objects_screen;      // (u, v, view depth); depth <= 0 behind the camera
uniform vec3 flareLight_objects_color;
uniform float flareLight_objects_intensity;  // light Intensity / 100
uniform float flareLight_objects_connected;
uniform float sourceEdge;      // > 0: the layer is off with the light beyond this share of the way from the centre to the side edge,
uniform float sourceFade;      // on within sourceFade inside it: the source is only seen through a gap (Varo-Panchro 0.7)

struct Flare
{
	vec2 uv;      // light position, texture space (outside 0..1 when off frame)
	vec2 pos;     // light position, frame heights from the frame centre
	vec2 here;    // this pixel, frame heights from the frame centre
	vec2 halfSize;    // half frame size, frame heights
	float edge;   // light position in edge units (0 centre, 1 edge, > 1 outside)
	float vis;    // 0..1, occlusion
	vec3 color;   // light colour * intensity * tint * master
};

vec2 flareAspect()
{
	return vec2(iResolution.x / iResolution.y, 1.0);
}

// edge units of any point given in frame heights from the centre
float flareEdge(vec2 p, vec2 halfSize)
{
	vec2 n = abs(p) / halfSize;
	return max(n.x, n.y);
}

// fraction of a small disc around the light not covered by geometry; 1 off frame (nothing to test)
float flareVisibility(vec2 uv, float depth)
{
	if (occlusion_flag < 0.5)
		return 1.0;
	const int TAPS = 12;
	const float GOLDEN_ANGLE = 2.39996323;
	vec2 radius = vec2(occlusionSize) / flareAspect();
	float seen = 0.0;
	for (int i = 0; i < TAPS; ++i)
	{
		float r = sqrt((float(i) + 0.5) / float(TAPS));
		float a = float(i) * GOLDEN_ANGLE;
		vec2 t = uv + vec2(cos(a), sin(a)) * r * radius;
		if (any(lessThan(t, vec2(0.0))) || any(greaterThan(t, vec2(1.0))))
			seen += 1.0;
		else   // in front of the light = covered; 1% slack for depth precision
			seen += step(depth, texture(linearDepthSampler, t).x * 1.01);
	}
	return seen / float(TAPS);
}

// false: no light, light off, or behind the camera
bool flareGet(out Flare f)
{
	f.uv = flareLight_objects_screen.xy;
	f.halfSize = 0.5 * flareAspect();
	f.pos = (f.uv - 0.5) * flareAspect();
	f.here = (texCoord - 0.5) * flareAspect();
	f.edge = flareEdge(f.pos, f.halfSize);
	if (distortion != 0.0)
	{
		// first-order inverse of P = p (1 + distortion |p|^2)
		f.here /= 1.0 + distortion * dot(f.here, f.here);
		f.pos /= 1.0 + distortion * dot(f.pos, f.pos);
	}
	f.vis = 0.0;
	f.color = vec3(0.0);
	if (flareLight_objects_connected < 0.5 || flareLight_objects_intensity <= 0.0
		|| flareLight_objects_screen.z <= 0.0)
		return false;
	f.vis = flareVisibility(f.uv, flareLight_objects_screen.z);
	f.color = flareLight_objects_color * flareLight_objects_intensity * tint_color * (0.01 * intensity_slider);
	if (sourceEdge > 0.0)
		f.vis *= 1.0 - smoothstep(sourceEdge - max(sourceFade, 1e-3), sourceEdge, abs(f.pos.x) / f.halfSize.x);
	return f.vis > 0.0;
}

// 1 while the light is inside the frame, fading to 0 at `reach` edge units outside it
float flareReach(float edge, float reach)
{
	return 1.0 - smoothstep(1.0, 1.0 + max(reach, 1e-3), edge);
}

// 0 outside the frame, 1 once the light is `depth` edge units inside (1 = peaks at the centre)
float flareInside(float edge, float depth)
{
	return 1.0 - smoothstep(1.0 - clamp(depth, 1e-3, 1.0), 1.0, edge);
}

// mirror point on the line light -> centre: k < 0 between the light and the centre, k > 0 beyond it
// (k = 1 is the classic mirrored ghost). Frame heights from the centre, like f.pos.
vec2 flareMirror(Flare f, float k)
{
	return -k * f.pos;
}

// this pixel in streak space: x along the streak from the light, y across it.
// angle in degrees (0 = horizontal), bow bends the streak (y offset = bow * x^2).
vec2 flareStreakSpace(Flare f, float angle, float bow)
{
	float a = radians(angle);
	vec2 dir = vec2(cos(a), sin(a));
	vec2 d = f.here - f.pos;
	vec2 s = vec2(dot(d, dir), dot(d, vec2(-dir.y, dir.x)));
	s.y -= bow * s.x * s.x;
	return s;
}

float flareHash(float n)
{
	return fract(sin(n * 12.9898) * 43758.5453);
}

// smooth 1D noise around a circle, n cells, no seam at +-pi
float flareAngularNoise(float angle, float n)
{
	float x = (angle / 6.2831853 + 0.5) * n;
	float i = floor(x);
	return mix(flareHash(mod(i, n) + 7.0), flareHash(mod(i + 1.0, n) + 7.0), smoothstep(0.0, 1.0, x - i));
}

// signed angle difference, -pi..pi
float flareAngleDiff(float a, float b)
{
	return mod(a - b + 3.14159265, 6.2831853) - 3.14159265;
}

// rainbow, t 0..1 from red to violet
vec3 flareSpectrum(float t)
{
	return clamp(abs(fract(vec3(0.0, 0.67, 0.33) + 0.85 * t) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
}

// smooth 1D value noise, one cell per unit, 0..1
float flareNoise(float x)
{
	float i = floor(x);
	return mix(flareHash(i), flareHash(i + 1.0), smoothstep(0.0, 1.0, x - i));
}

// image sprite (textures/): q is -1..1 across the image, x right, y up; black
// outside. Callers skip it when their texture mix is 0, so an unconnected sampler is never read.
vec3 flareSprite(sampler2D tex, vec2 q)
{
	if (any(greaterThan(abs(q), vec2(1.0))))
		return vec3(0.0);
	return texture(tex, 0.5 + 0.5 * q).rgb;
}

// screen blend: lifts without clipping, lowers contrast like real glare. Every type ends here, so the
// glass texture is applied here, to the flare light only.
vec3 flareScreen(vec3 src, vec3 light)
{
	if (glassAmount > 0.0)
		light *= 1.0 + glassAmount * glassGain * texture(glassSampler, texCoord).rgb;   // dirt lights up, never dims
	if (smudgeAmount > 0.0)
		light *= mix(1.0, min(smudgeGain * dot(texture(smudgeSampler, texCoord).rgb, vec3(0.333)), 1.5), clamp(smudgeAmount, 0.0, 1.0));   // capped: specks in the image must not turn into hot spots
	if (rays > 0.0)
	{
		vec2 d = (texCoord - flareLight_objects_screen.xy) * flareAspect();
		float a = atan(d.y, d.x);
		// none on the core: the hot centre stays soft
		light *= 1.0 + rays * smoothstep(0.05, 0.3, length(d)) * (1.2 * flareAngularNoise(a, rayCount) + 0.8 * flareAngularNoise(a, floor(0.31 * rayCount)) - 1.0);
	}
	light += whiteHot * max(max(light.r, max(light.g, light.b)) - hotKnee, 0.0);
	return 1.0 - (1.0 - clamp(src, 0.0, 1.0)) * (1.0 - clamp(light, 0.0, 1.0)) + max(src - 1.0, 0.0);
}

// ---- generated by make_flares.py from GLSL/src/aa_flare_edge.glsl ----

// AA Flare: Edge Flare (catalogue rule 5 and the out-of-frame specialists). Flares that live while the
// light is near the frame edge, mostly just outside it, and stay pinned to that edge:
//   glow      soft blob on the edge, stretch it for a sliver or a beam (Leitz Hugo, Nikon AI-S 15, M0.8)
//   crescent  arc of a big circle reaching in from the edge, optionally rainbow (Leitz Prime, Mir-20,
//             Viltrox, Proteus corner flash)
//   band      lens-shaped horizontal glow across the frame at the light's height (Ultra-Vista)
// opposite_flag puts glow and crescent on the edge facing the light (Mir-20, Viltrox).
// crescentSampler / crescentTex: an image arc instead of the drawn one (a rim-arc image), fitted to
// the same circle, tinted by crescent_color.
//
// Timing, in edge units (see the core): strength = gaussian of (light edge - peak) / width. A peak above
// 1 is outside the frame (Ultra-Vista about 1.2, Mir-20 1.4), 1.0 on the edge (Proteus, width 0.05).
// The same window plays on entry and on exit: the shader cannot tell which way the light moves.
// Every edge gets its own glow / crescent, timed by the light's distance to that edge alone (the side edges by
// the horizontal distance, top and bottom by the vertical one), so nothing jumps from one edge to the other
// when the light gets nearer to another edge (it used to pop from the side to the top). The band uses the
// overall edge distance.

uniform float peak;
uniform float width;
uniform float opposite_flag;
uniform float sideOnly_flag;     // glow / crescent only on the left and right edges (Panavision G)
uniform float farEdge;           // > 0: the far side edge too, at this fraction; both are equal with the light in the middle, so
                                 // nothing pops when it crosses (Lomo fixed bars 0.5)

uniform float glowAmount;
uniform vec3 glow_color;
uniform float glowSize;          // frame heights
uniform float glowStretch;       // 1 round, > 1 along the edge (sliver), < 1 across it (beam)
uniform sampler2D glowSampler;   // image glow (smoke.png: streaky frosted band, Panavision G), x along the edge
uniform float glowTex;           // 0 drawn, 1 the image, tinted by glow_color
// second image sliding over the first as the light moves (Panavision G shimmering glass band): it modulates the
// glow (glowDetail 0 off, 1 = from 0.3x to 1.7x), glowDetailScale times finer, mirrored-repeated, and shifts along the edge
// by glowScroll per edge unit of light travel
uniform sampler2D glowDetailSampler;
uniform float glowDetail;
uniform float glowDetailScale;
uniform float glowScroll;
// the glow sways slowly along its edge as the light travels (frame heights, a sine of the light's x), and a soft seamless grey
// image (ghost_matter, 0.5 = no change) slides over it twice in opposite directions: matter that keeps changing (Laowa stains)
uniform float glowDrift;
uniform sampler2D glowMatterSampler;
uniform float glowMatter;        // 0 off, 1 = from 0x to 2x
uniform float glowMatterScale;   // repeats per frame height
uniform float glowMatterSlide;   // image widths per frame height of the light's x

uniform float crescentAmount;
uniform vec3 crescent_color;
uniform float crescentRadius;    // circle radius, frame heights
uniform float crescentDepth;     // how far the arc reaches into the frame, frame heights
uniform float crescentWidth;     // ring thickness, frame heights
uniform float crescentSpectrum;  // 0 plain colour, 1 rainbow across the ring
uniform sampler2D crescentSampler;
uniform float crescentTex;

uniform float bandAmount;
uniform vec3 band_color;
uniform float bandHeight;        // half height at the centre, frame heights
uniform float bandLength;        // 1 = tips on the left and right edges

// glow + crescent pinned to one edge (outward normal n) at the point nearest p
vec3 edgeFlare(Flare f, vec2 p, vec2 n, float dist)
{
	vec2 a = clamp(p, -f.halfSize, f.halfSize);
	a = (n.x != 0.0) ? vec2(n.x * f.halfSize.x, a.y) : vec2(a.x, n.y * f.halfSize.y);
	vec2 tng = vec2(-n.y, n.x);
	a += tng * glowDrift * sin(2.2 * f.pos.x + 1.3 * (n.x + n.y));
	vec2 d = f.here - a;

	vec2 g = vec2(dot(d, tng) / max(glowStretch, 1e-3), dot(d, n)) / max(glowSize, 1e-3);
	vec3 light = glowAmount * glow_color * exp(-dot(g, g));
	if (glowTex > 0.0)
		light = mix(light, glowAmount * glow_color * flareSprite(glowSampler, 0.5 * g) * exp(-0.25 * dot(g, g)), clamp(glowTex, 0.0, 1.0));
	if (glowDetail > 0.0)
	{
		vec2 u2 = 0.5 + 0.5 * g * max(glowDetailScale, 1e-3) + vec2(glowScroll * dist, 0.0);
		u2 = abs(fract(0.5 * u2) * 2.0 - 1.0);   // mirrored repeat: no seams
		float m2 = dot(texture(glowDetailSampler, u2).rgb, vec3(0.333));
		light *= mix(1.0, 0.3 + 1.4 * m2, clamp(glowDetail, 0.0, 1.0));
	}
	if (glowMatter > 0.0)
	{
		vec2 ma = glowMatterScale * f.here + vec2(glowMatterSlide * f.pos.x, 0.3 * glowMatterSlide * f.pos.x);
		vec2 mb = 1.7 * glowMatterScale * f.here - vec2(1.3 * glowMatterSlide * f.pos.x, -0.37);
		float t = texture(glowMatterSampler, abs(mod(ma, 2.0) - 1.0)).r + texture(glowMatterSampler, abs(mod(mb, 2.0) - 1.0)).g;
		light *= mix(1.0, t, clamp(glowMatter, 0.0, 1.0));
	}

	float R = max(crescentRadius, 1e-3);
	vec2 cc = a + n * (R - crescentDepth);
	float ring = (length(f.here - cc) - R) / max(crescentWidth, 1e-3);
	vec3 rim = mix(crescent_color, flareSpectrum(clamp(0.5 - 0.35 * ring, 0.0, 1.0)), clamp(crescentSpectrum, 0.0, 1.0));
	vec3 arc = rim * exp(-ring * ring);
	if (crescentTex > 0.0)
	{
		// Light_Rim: arc of a circle of radius 0.73 centred 0.38 left of the image centre, bulging right;
		// image right = into the frame (-n)
		float s = R / 0.73;
		vec2 e = f.here - (cc - n * 0.38 * s);
		vec3 img = crescent_color * flareSprite(crescentSampler, vec2(dot(e, -n), dot(e, -tng)) / s);
		arc = mix(arc, img, clamp(crescentTex, 0.0, 1.0));
	}
	return light + crescentAmount * arc;
}

float edgeWindow(float dist)
{
	float t = (dist - peak) / max(width, 1e-3);
	return exp(-t * t);
}

void main()
{
	vec4 src = texture(inputSampler, texCoord);
	Flare f;
	if (!flareGet(f))
	{
		FragColor = src;
		return;
	}

	vec2 p = (opposite_flag > 0.5) ? -f.pos : f.pos;
	float ex = abs(p.x) / f.halfSize.x;
	float ey = abs(p.y) / f.halfSize.y;
	float wx = edgeWindow(ex);
	float wy = (sideOnly_flag > 0.5) ? 0.0 : edgeWindow(ey);
	float wb = edgeWindow(f.edge);
	if (wx < 1e-3 && wy < 1e-3 && (wb < 1e-3 || bandAmount <= 0.0))
	{
		FragColor = src;
		return;
	}

	vec3 light = vec3(0.0);
	// not sign(): 0 at the frame centre would leave the flare on no edge, over the whole frame
	float sx = (p.x >= 0.0) ? 1.0 : -1.0;
	float sy = (p.y >= 0.0) ? 1.0 : -1.0;
	if (wx >= 1e-3)
	{
		light += wx * mix(1.0, farEdge, (farEdge > 0.0) ? 1.0 - clamp(ex, 0.0, 1.0) : 0.0) * edgeFlare(f, p, vec2(sx, 0.0), ex);
		if (farEdge > 0.0)
			light += wx * farEdge * edgeFlare(f, p, vec2(-sx, 0.0), ex);
	}
	if (wy >= 1e-3)
		light += wy * edgeFlare(f, p, vec2(0.0, sy), ey);

	float x = f.here.x / (f.halfSize.x * max(bandLength, 1e-3));
	float h = bandHeight * sqrt(max(1.0 - x * x, 0.0));
	float dy = f.here.y - f.pos.y;
	light += wb * bandAmount * band_color * ((h > 1e-4) ? exp(-dy * dy / (h * h)) : 0.0);

	FragColor = vec4(flareScreen(src.rgb, light * f.color * f.vis), src.a);
}
