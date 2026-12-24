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

// ---- generated by make_flares.py from GLSL/src/aa_flare_veil.glsl ----

// AA Flare: Vintage Veil (catalogue family C). Huge soft bloom around the light plus a milky lift of
// the whole frame, stacked on any other flare. Reference lenses: Kowa Anamorphic and Angenieux R2
// (soft ramp, rampIn 1), Cineovision and Lomo Square Front (hard switch, rampIn about 0.1).
//
// Timing, in edge units (see the core): the bloom is full strength inside the frame and fades out
// over bloomReach outside it; the lift switches on at the edge and reaches full strength rampIn
// inside. On the reference clips 1 s of travel is about 0.2 edge units.
//
// hole (Hawk Class-X entry): while the light is just outside the frame the lift is on everywhere except a dark
// ellipse around the light (holeSize across x, holeAspect wide:tall); it fills in as the light comes 0.1
// edge units inside. holeLift: that lift before entry, fraction of liftAmount; holeReach: edge units outside
// the frame where it starts. holeAmount 0 = off.
// haloShadow: the lift is dimmed by this much inside the anchored halo ellipse (an ellipse centred on the
// frame through the light, haloAspect wide:tall, as the Rings halo with haloPull 1), fading out as the halo
// shrinks (squashed radius 0.3 to 0.2 frame heights). Hawk Class-X: 0.5 / 2.
//
// bloomSampler / bloomTex: an image instead of the round core of the bloom (smoke.png,
// a mottled glow), centred on the light, 2 x bloomSize across each side, faded round. The tail stays drawn.

uniform float bloomAmount;
uniform float bloomSize;      // frame heights, at the frame edge
uniform float bloomTail;      // 0 = gaussian only, 1 = long veiling tail across the frame
uniform float centreGrowth;   // bloom size added when the light reaches the centre (1 = twice)
uniform float bloomAspect;    // > 1 wider than tall (Nanomorph core 1.8), the barrel shadow stays round
uniform float bloomReach;     // edge units outside the frame
uniform float liftAmount;     // frame-wide milky lift
uniform float rampIn;         // edge units inside the frame to full lift, 1 = peaks at the centre
uniform float barrelShadow;   // dark lens-barrel disc around the bloom (Kowa, Angenieux R2)
uniform float barrelSize;     // its radius, frame heights
uniform float holeAmount;
uniform float holeSize;       // frame heights, horizontal half-axis
uniform float holeAspect;
uniform float holeReach;
uniform float holeLift;
uniform float haloShadow;
uniform float haloAspect;
uniform sampler2D bloomSampler;
uniform float bloomTex;

void main()
{
	vec4 src = texture(inputSampler, texCoord);
	Flare f;
	if (!flareGet(f))
	{
		FragColor = src;
		return;
	}

	float centre = 1.0 - clamp(f.edge, 0.0, 1.0);
	float r = max(bloomSize, 1e-3) * (1.0 + centreGrowth * centre);
	vec2 d = f.here - f.pos;
	float dd = dot(d, d);
	d.x /= max(bloomAspect, 1e-3);
	float de = dot(d, d);
	vec3 core = vec3(exp(-de / (r * r)));
	if (bloomTex > 0.0)
	{
		// Element_Smoke peaks around 0.33, x3 brings it near the drawn core; its borders are not black,
		// so fade it out before the image edge
		vec2 q = d / (2.0 * r);
		float fade = 1.0 - smoothstep(0.5, 1.0, length(q));
		core = mix(core, 3.0 * fade * flareSprite(bloomSampler, q), clamp(bloomTex, 0.0, 1.0));
	}
	vec3 bloom = mix(core, vec3(r * r / (r * r + de)), clamp(bloomTail, 0.0, 1.0));
	bloom *= bloomAmount * flareReach(f.edge, bloomReach);

	float lift = liftAmount * flareInside(f.edge, rampIn);
	if (holeAmount > 0.0)
	{
		float e = length(vec2(d.x * max(bloomAspect, 1e-3) / max(holeAspect, 1e-3), d.y)) / max(holeSize / holeAspect, 1e-3);
		float t = holeAmount * smoothstep(0.9, 1.0, f.edge);
		lift = max(lift, t * holeLift * liftAmount * flareReach(f.edge, holeReach)) * (1.0 - t * (1.0 - smoothstep(0.95, 1.05, e)));
	}

	if (haloShadow > 0.0)
	{
		vec2 sq = vec2(1.0 / max(haloAspect, 1e-3), 1.0);
		float hr = max(length(f.pos * sq), 1e-3);
		// gone near the centre, where the halo is small (clip: lit inside at 10.5 s)
		lift *= 1.0 - haloShadow * smoothstep(0.2, 0.3, hr) * (1.0 - smoothstep(0.6, 1.0, length(f.here * sq) / hr));
	}

	// the barrel cuts the bloom off and darkens outside it, as strong as the veil around it
	float barrel = smoothstep(0.85, 1.15, sqrt(dd) / max(barrelSize, 1e-3));
	float shadow = barrelShadow * barrel * clamp(lift + bloom.g, 0.0, 1.0);

	vec3 veil = f.color * f.vis * (bloom * (1.0 - barrelShadow * barrel) + lift);
	FragColor = vec4(flareScreen(src.rgb * (1.0 - shadow), veil), src.a);
}
