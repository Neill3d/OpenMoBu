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

// ---- generated by make_flares.py from GLSL/src/aa_flare_star.glsl ----

// AA Flare: Star & Crown (catalogue F). Rays around the light:
//   spikes  aperture spikes at fixed angles (spikeAngle, degrees from horizontal), unevenness gives random
//           lengths and widths (Minolta Rokkor X-star, Masterbuilt irregular burst; 2 spikes at 90 = the
//           anamorphic vertical spike)
//   crown   fan of wedge rays that always faces away from the frame centre and turns with the light,
//           optional rainbow edges (Konica Hexanon, Tamashii; Lomo rake fan, Atlas Orion one-sided fan)
//   spray   radial streaky texture that turns with the light; spraySide 1 = only on the side away from
//           the centre (Cooke Speed Panchro, B&L Baltar, Super Baltar)
//   glare   diffraction glare image around the light (textures//glare_*.png, made by make_glare.py
//           from an aperture: blade spikes plus a fur of fine rays), fixed on the lens like the spikes.
//           The images are log encoded; glareContrast raises them (higher = tighter glare)
//
// Timing (edge units, see the core): everything lives while the light is up to `reach` outside the frame
// (these lenses: nothing outside, 0.05). centreGrowth lengthens every ray as the light reaches the centre
// (Masterbuilt burst swells, 2 = three times as long).

uniform float reach;
uniform float centreGrowth;

uniform float spikeAmount;
uniform vec3 spike_color;
uniform float spikes;           // 1-16
uniform float spikeAngle;       // degrees
uniform float spikeLength;      // frame heights
uniform float spikeWidth;       // frame heights
uniform float unevenness;       // 0-1
uniform float seed;

uniform float crownAmount;
uniform vec3 crown_color;
uniform float crownSpectrum;
uniform float crownRays;        // 1-16
uniform float crownSpread;      // degrees, whole fan
uniform float crownRayWidth;    // degrees, each ray
uniform float crownLength;      // frame heights

uniform float sprayAmount;
uniform vec3 spray_color;
uniform float sprayLength;      // frame heights
uniform float sprayDensity;     // streaks around the light
uniform float sprayFull;        // > 0: with the light within this horizontal distance of the frame centre (frame heights) the spray opens up all around (Konica)
uniform float spraySpectrum;    // 0-1: a rainbow across every streak (Konica iridescent burst)
uniform float sprayArc;         // > 0: instead, the spray is revealed by a wedge wipe from the core around the away direction, uncovering this many
uniform float sprayArcMid;      // degrees of it (at sprayLength) with the light at the side edge, and this many in the middle (Konica 160 to 260)
uniform float sprayWipeRadius;  // > 0: the wipe is the edge of a disc of this radius (frame heights) on the centre side, not a wedge
uniform float spraySide;        // 0 all around, 1 only away from the centre

uniform float glareAmount;
uniform vec3 glare_color;
uniform sampler2D glareSampler;
uniform float glareSize;        // half the image, frame heights
uniform float glareAspect;      // > 1 stretches the image sideways (anamorphic cores, Panavision G 1.5)
uniform float glareContrast;
uniform float glareSpin;        // degrees the image turns per frame height of the light's x, inside the squeeze (Xelmus anamorphic star)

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
	if (env <= 0.0)
	{
		FragColor = src;
		return;
	}

	vec2 d = f.here - f.pos;
	float r = length(d);
	float a = atan(d.y, d.x);
	float grow = 1.0 + centreGrowth * (1.0 - clamp(f.edge, 0.0, 1.0));
	vec2 away = (length(f.pos) > 1e-4) ? normalize(f.pos) : vec2(0.0, 1.0);
	float awayAngle = atan(away.y, away.x);
	vec3 light = vec3(0.0);

	int n = int(clamp(spikes, 1.0, 16.0) + 0.5);
	float uneven = clamp(unevenness, 0.0, 1.0);
	for (int i = 0; i < 16; ++i)
	{
		if (i >= n)
			break;
		float h = float(i) * 3.0 + seed * 101.0;
		float th = radians(spikeAngle) + 6.2831853 * float(i) / float(n);
		float across = r * sin(abs(flareAngleDiff(a, th)));
		if (abs(flareAngleDiff(a, th)) > 1.5707963)
			continue;   // each spike is one-sided; opposite spikes come from the other i
		float len = spikeLength * grow * mix(1.0, 0.3 + 1.4 * flareHash(h + 1.0), uneven);
		float w = max(spikeWidth * mix(1.0, 0.4 + 1.2 * flareHash(h + 2.0), uneven), 1e-4);
		light += spikeAmount * spike_color * exp(-across * across / (w * w)) * exp(-r / max(len, 1e-4));
	}

	int m = int(clamp(crownRays, 1.0, 16.0) + 0.5);
	float rw = max(radians(crownRayWidth), 1e-4);
	for (int j = 0; j < 16; ++j)
	{
		if (j >= m)
			break;
		float h = float(j) * 3.0 + seed * 57.0 + 500.0;
		float th = awayAngle + radians(crownSpread) * ((m > 1) ? float(j) / float(m - 1) - 0.5 : 0.0);
		float t = flareAngleDiff(a, th) / rw;
		if (abs(t) > 3.0)
			continue;
		vec3 c = mix(crown_color, flareSpectrum(clamp(0.5 + 0.35 * t, 0.0, 1.0)), clamp(crownSpectrum, 0.0, 1.0));
		float len = crownLength * grow * (0.5 + flareHash(h + 1.0));
		light += crownAmount * c * exp(-t * t) * exp(-r / max(len, 1e-4)) * smoothstep(0.0, 0.02, r);
	}

	// spray turns with the light: angles measured from the away direction; with the wipe (sprayArc) the rays stay put on screen and
	// only the wipe moves
	float sprayN = max(floor(sprayDensity), 3.0);
	float sprayA = (sprayArc > 0.0) ? a : flareAngleDiff(a, awayAngle);
	float streaks = flareAngularNoise(sprayA, sprayN);
	float sideAmount = clamp(spraySide, 0.0, 1.0) * ((sprayFull > 0.0) ? smoothstep(0.0, sprayFull, abs(f.pos.x)) : 1.0);
	float side = mix(1.0, smoothstep(-0.2, 0.6, dot(d / max(r, 1e-4), away)), sideAmount);
	if (sprayArc > 0.0)
	{
		float arc = radians(mix(sprayArcMid, sprayArc, clamp(abs(f.pos.x) / max(f.halfSize.x, 1e-3), 0.0, 1.0)));
		float wipe = sprayLength * grow * cos(0.5 * arc);   // the wipe line along the away direction: ahead of the light under 180 degrees, behind it over
		if (sprayWipeRadius > 0.0)
			side = smoothstep(sprayWipeRadius - 0.006, sprayWipeRadius + 0.006, length(d - (wipe - sprayWipeRadius) * away));
		else   // a wedge from the core, like a slice taken out of a cheese, toward the centre
			side = 1.0 - smoothstep(0.5 * arc - 0.05, 0.5 * arc + 0.05, abs(flareAngleDiff(a, awayAngle)));
	}
	vec3 sprayColor = spray_color;
	if (spraySpectrum > 0.0)
		sprayColor = mix(spray_color, spray_color * 1.6 * flareSpectrum(fract((sprayA / 6.2831853 + 0.5) * sprayN)), clamp(spraySpectrum, 0.0, 1.0));   // a rainbow across every ray
	light += sprayAmount * sprayColor * streaks * streaks * side * exp(-r / max(sprayLength * grow, 1e-4));

	if (glareAmount > 0.0)
	{
		vec2 gd = d / vec2(max(glareAspect, 1e-3), 1.0);
		float ga = radians(glareSpin * f.pos.x);
		gd = vec2(cos(ga) * gd.x + sin(ga) * gd.y, cos(ga) * gd.y - sin(ga) * gd.x);
		vec3 g = flareSprite(glareSampler, gd / max(glareSize * grow, 1e-4));
		light += glareAmount * glare_color * pow(g, vec3(max(glareContrast, 0.1)));
	}

	FragColor = vec4(flareScreen(src.rgb, light * f.color * f.vis * env), src.a);
}
