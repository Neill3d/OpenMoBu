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

// ---- generated by make_flares.py from GLSL/src/aa_flare_streak.glsl ----

// AA Flare: Anamorphic Streak (catalogue A1, A2, A3, A7). A solid streak through the light:
//   lines    1-5 thin stacked lines (A1 one line: Nanomorph; A2 stacked: Orion, Ultra-Vista)
//   band     soft wide band under the lines (A2 banded, A3 thick silver band: Orion SF)
//   taper    1 = lens-shaped, thick at the light and pointed at the ends (A7 Cooke Anamorphic SF)
//   ellipse  bright elongated segment riding the streak at mirror position ellipseK (Orion SF, Cooke,
//            Mercury); it slides against the light
// angle tilts the streak (Ultra-Panatar II), bow bends it (Viltrox).
// Detail (real streaks are not clean lines):
//   lineCore  white centre of the lines, fading to line_color over hotLength from the light
//   flicker   brightness and width vary along the streak, cells about flickerScale long; the pattern is
//             fixed on the frame (it comes from the glass), the light slides along it
//   hairs     up to 8 faint fine lines within hairSpread of the streak, broken into long dashes
//
// Timing (edge units, see the core): the streak lives while the light is up to `reach` outside the
// frame (Nanomorph 0.1 pops on at entry, Orion 0.3, Orion SF 0.6 = 3 s lead and tail).
// centreGrowth thickens it as the light reaches the centre (Orion SF).
// tail: while the light is outside the frame (up to tailReach edge units), a faint fragment of the streak
// stays on the FAR side of the frame, not attached to the light: its far end tailFar (fraction of the frame
// width) from the far edge, its near end pulling back from the near edge toward it as the light goes further
// out (Nanomorph lead-in and tail: 0.15 edge units, ~1 s).

uniform float reach;
uniform float insideFade;       // > 0: the streak fades out over this many edge units inside the frame, so it only
                                // shows as the light crosses the edge (Hawk Class-X entry / exit glare: 0.2)
uniform float streakLength;     // falloff distance from the light, frame heights (3 = full width)
uniform float angle;            // degrees
uniform float bow;
uniform float taper;
uniform float centreGrowth;
uniform float outsideNear;      // 0-1: while the light is at or past the edge, the half of the streak nearest it fades
                                // (Orion SF: the band lives on the far side before entry and after exit; the ellipse stays)
uniform float tailAmount;
uniform float tailReach;        // edge units outside the frame
uniform float tailFar;          // 0-1 of the frame width

uniform float lineAmount;
uniform vec3 line_color;
uniform float lineWidth;        // frame heights
uniform float lines;            // 1-5
uniform float lineSpacing;      // frame heights

uniform float bandAmount;
uniform vec3 band_color;
uniform float bandWidth;        // frame heights

uniform float lineCore;        // 0-1
uniform float hotLength;       // frame heights
uniform float flicker;         // 0-1
uniform float flickerScale;    // frame heights
uniform float hairAmount;
uniform float hairs;           // 0-8
uniform float hairSpread;      // frame heights
uniform float seed;

uniform float ellipseAmount;
uniform vec3 ellipse_color;
uniform float ellipseK;
uniform float ellipseLength;    // frame heights
uniform float ellipseHeight;    // frame heights

void main()
{
	vec4 src = texture(inputSampler, texCoord);
	Flare f;
	if (!flareGet(f))
	{
		FragColor = src;
		return;
	}
	float env = flareReach(f.edge, reach);
	if (insideFade > 0.0)
		env *= smoothstep(1.0 - insideFade, 1.0, f.edge);
	float tail = 0.0;
	if (tailAmount > 0.0 && f.edge > 1.0)
	{
		float gone = clamp((f.edge - 1.0) / max(tailReach, 1e-3), 0.0, 1.0);
		float p = 0.5 + 0.5 * sign(f.pos.x) * f.here.x / f.halfSize.x;    // 0 far edge, 1 near edge
		float near = mix(0.95, tailFar + 0.25, gone);
		tail = tailAmount * (1.0 - smoothstep(0.4, 1.0, gone))
			* smoothstep(tailFar, tailFar + 0.2, p) * (1.0 - smoothstep(near - 0.25, near, p));
	}
	env = max(env, tail);
	if (env <= 0.0)
	{
		FragColor = src;
		return;
	}

	vec2 s = flareStreakSpace(f, angle, bow);
	float len = max(streakLength, 1e-3);
	float along = exp(-abs(s.x) / len);
	float thick = (1.0 + centreGrowth * (1.0 - clamp(f.edge, 0.0, 1.0)))
		* mix(1.0, sqrt(max(1.0 - s.x * s.x / (len * len), 0.0)), clamp(taper, 0.0, 1.0));

	float a = radians(angle);
	vec2 dir = vec2(cos(a), sin(a));
	float u = s.x + dot(f.pos, dir);   // along the streak, fixed on the frame
	float fs = max(flickerScale, 1e-3);
	float fl = clamp(flicker, 0.0, 1.0);
	float wob = 0.65 * flareNoise(u / fs + seed * 17.0) + 0.35 * flareNoise(u / (0.3 * fs) + 31.0 + seed * 17.0);
	float var = mix(1.0, 0.3 + 1.4 * wob, fl);
	float hot = clamp(lineCore, 0.0, 1.0) * exp(-abs(s.x) / max(hotLength, 1e-3));

	float w = max(lineWidth * thick * mix(1.0, 0.6 + 0.8 * flareNoise(u / fs + 71.0 + seed * 17.0), fl), 1e-4);
	int n = int(clamp(lines, 1.0, 5.0) + 0.5);
	float mid = 0.5 * float(n - 1);
	vec3 ln = vec3(0.0);
	for (int i = 0; i < 5; ++i)
	{
		if (i >= n)
			break;
		float k = float(i) - mid;
		float y = (s.y - k * lineSpacing * thick) / w;
		ln += exp(-y * y) * (1.0 - 0.4 * abs(k) / max(mid, 1.0)) * mix(line_color, vec3(1.0), hot * exp(-4.0 * y * y));
	}
	float bw = max(bandWidth * thick, 1e-4);
	vec3 light = along * (lineAmount * ln * var + bandAmount * band_color * exp(-s.y * s.y / (bw * bw)));

	int nh = int(clamp(hairs, 0.0, 8.0) + 0.5);
	float hl = 0.0;
	for (int i = 0; i < 8; ++i)
	{
		if (i >= nh)
			break;
		float h = float(i) * 5.0 + seed * 101.0 + 300.0;
		float yy = (s.y - hairSpread * thick * (2.0 * flareHash(h + 1.0) - 1.0)) / (0.5 * w);
		float dash = flareNoise(u / (fs * (1.0 + 2.0 * flareHash(h + 2.0))) + h);
		hl += exp(-yy * yy) * (0.3 + 0.7 * flareHash(h + 3.0)) * smoothstep(0.35, 0.75, dash);
	}
	light += along * hairAmount * line_color * hl;
	if (outsideNear > 0.0)
	{
		float p = 0.5 + 0.5 * sign(f.pos.x) * f.here.x / f.halfSize.x;    // 0 far edge, 1 near edge
		light *= 1.0 - clamp(outsideNear, 0.0, 1.0) * smoothstep(0.9, 1.1, f.edge) * smoothstep(0.45, 0.75, p);
	}

	// the ellipse rides the streak at the along-position of the mirror point
	float mx = dot(flareMirror(f, ellipseK) - f.pos, dir);
	vec2 e = vec2((s.x - mx) / max(ellipseLength, 1e-4), s.y / max(ellipseHeight * thick, 1e-4));
	light += ellipseAmount * ellipse_color * exp(-dot(e, e));

	FragColor = vec4(flareScreen(src.rgb, light * f.color * f.vis * env), src.a);
}
