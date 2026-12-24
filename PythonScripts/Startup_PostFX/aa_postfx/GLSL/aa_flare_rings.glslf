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

// ---- generated by make_flares.py from GLSL/src/aa_flare_rings.glsl ----

// AA Flare: Halo & Spectral Rings (catalogue B1, B3, E).
//   halo      ring through the light, its centre pulled toward the frame centre (haloPull 1 = centred
//             on the frame): big near the edges, small at the centre (Rainbow Halo, V-Lite arc).
//             outer: a rainbow ring outerGap outside it. scratch: radial scratch texture.
//   crescent  thick ring at mirror position crescentK (see flareMirror) that is an arc while the light is
//             off-centre and closes into a full ring at the centre (Cooke Varo-Panchro, Voigtlander Zoomar)
//   ripple    fine concentric target rings at mirror position rippleK, strongest when the light is near or
//             just outside the edge (Dyaliscope, Scanoscope)
// Big rainbow rings that just slide mirrored (Sigma Classic, Clavius) are Ghost Chain ghosts with
// rimSpectrum.
// haloSampler / crescentSampler with haloTex / crescentTex: an image ring instead of the drawn one
// (a ring image), fitted so its ring (radius 0.7 of the image) lands on the drawn ring, image right
// toward the light; tinted by the ring colour.
// crescentRim_flag: the crescent texture is a rim arc (a rim-arc image) instead of a ring; it is fitted to
// the crescent circle and mirrored onto its left and right sides. For barrel rings bigger than the frame,
// whose sides show as arcs on the side edges (Laowa Nanomorph).
//
// Timing (edge units, see the core): halo and crescent live while the light is up to `reach` outside the
// frame; the ripple has its own window: gaussian of (light edge - ripplePeak) / rippleSpread.

uniform float reach;
uniform float aspect;            // > 1 wide ellipses (anamorphic Hawk)

uniform float haloAmount;
uniform vec3 halo_color;
uniform float haloPull;
uniform float haloWidth;         // frame heights
uniform float haloReach;         // edge units outside the frame where the halo fades in (Hawk 0.03: only once the light is in)
uniform float haloSide;          // 0-1: far side dimmed to 1 - haloSide, light side up to 1 + haloSide thicker (Hawk 0.6)
uniform float outerAmount;
uniform float outerGap;          // frame heights
uniform float scratch;           // 0-1
uniform float scratchDensity;    // streaks around the ring
uniform sampler2D haloSampler;
uniform float haloTex;

uniform float crescentAmount;
uniform vec3 crescent_color;
uniform float crescentSpectrum;
uniform float crescentK;
uniform float crescentRadius;    // frame heights
uniform float crescentWidth;     // frame heights
uniform float crescentOpen;      // 0 always a full ring, 1 a half ring when the light is at the edge,
                                 // < 0 the same on the side away from the light (Rainbow Halo)
uniform sampler2D crescentSampler;
uniform float crescentTex;
uniform float crescentRim_flag;
uniform float crescentCut;       // 0 as crescentOpen says, 1 = a clean half ring from halfway to the edge on
                                 // (Orion SF: only the outer arc, a faint full ring only in the middle)
uniform float crescentWiden;     // as the light nears the centre horizontally the crescent widens by this much and
uniform float crescentFlat;      // flattens by this much: Orion SF arc around the light at the edges, wide flat arch
                                 // over it in the middle (1.4 / 0.4)
uniform float crescentDesat;     // 0-1: crescent toward grey, for a saturated image rainbow (Hawk)
uniform float crescentGate;      // edge units: the crescent fades in from 0.1 below this to it (0 = always on;
                                 // Hawk 0.78 = only near the edges, the middle has the ripple rings)

// bird (Orion SF "flying bird"): two rainbow wings from the light, a gull shape. Each wing rises from the light
// to birdHeight at 0.45 birdSpan and falls back toward the tip at birdSpan. The body points away from the centre
// (light direction with y scaled by birdTilt, so the bird turns upright as the light nears the middle); near the
// middle birdFlat joins the wings with a flat segment over the light instead of meeting in it. Rainbow across
// the wing, red outside.
uniform float birdAmount;
uniform vec3 bird_color;
uniform float birdSpectrum;
uniform float birdHeight;        // frame heights
uniform float birdSpan;          // half span, frame heights
uniform float birdWidth;         // frame heights
uniform float birdTilt;
uniform float birdFlat;          // 0-1
uniform float birdSoft;          // 0-1: soft glow 3x wider around the line, colours spread over it (Orion 0.7)
uniform float birdBreak;         // 0-1: brightness and width vary along each wing (Orion 0.6)

uniform float rippleAmount;
uniform vec3 ripple_color;
uniform float rippleSpectrum;
uniform float rippleK;
uniform float rippleRadius;      // outermost ring, frame heights
uniform float rippleCount;       // rings
uniform float rippleInner;       // 0-1 of rippleRadius: rings only from there out (Hawk: a band outside the halo)
uniform float ripplePeak;
uniform float rippleSpread;
uniform float rippleSide;        // 0-1: the side toward the light dimmed to 1 - rippleSide; the sides and the far side
                                 // stay full (Hawk 1: rings below and beside the light, none above it)
uniform float rippleBreak;       // 0-1: ripple broken into dashes by radial streaks from the light (rayCount streaks per turn; Hawk 0.8)
// image ring (radius 0.62-0.95 of the image, Rainbow2) repeated as every band instead of the drawn colours, tinted by ripple_color
uniform sampler2D rippleSampler;
// live: a seamless grey image (0.5 = no change, ghost_matter) multiplied over the whole layer, looked up twice at different scales
// sliding opposite ways as the light moves, so the rings' matter keeps changing (as the ghosts' live)
uniform sampler2D liveSampler;
uniform float liveAmount;
uniform float liveScale;      // repeats per frame height
uniform float liveSlide;      // image widths per frame height of the light's x
uniform float rippleTex;
uniform float rippleSpin;        // radians per frame height of horizontal light travel; every second band turns half as fast (Hawk 0.5)

float ring(float dist, float radius, float width)
{
	float t = (dist - radius) / max(width, 1e-4);
	return exp(-t * t);
}

// image ring around centre c, radius r, image right along dir; p already squashed like c
vec3 ringImage(sampler2D tex, vec2 d, float r, vec2 dir)
{
	vec2 q = d / max(r / 0.7, 1e-4);
	return flareSprite(tex, vec2(dot(q, dir), dot(q, vec2(-dir.y, dir.x))));
}

vec3 rainbow(float dist, float radius, float width)
{
	return flareSpectrum(clamp(0.5 + 0.5 * (dist - radius) / max(width, 1e-4), 0.0, 1.0));
}

// wing height (in birdHeight units) at distance x from the body: rises from the body to 1 at a, falls to 0 at the
// tip w. e rounds the meeting point: u is replaced by a soft |u| that never drops below about e / sqrt(1 + e^2)
float birdProfile(float x, float a, float w, float e)
{
	if (x >= a)
	{
		float t = (x - a) / (w - a);
		return birdHeight * (1.0 - t * t);
	}
	float u = sqrt((x / a) * (x / a) + e * e) / sqrt(1.0 + e * e);
	return birdHeight * (1.0 - (1.0 - u) * (1.0 - u));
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
	vec2 squash = vec2(1.0 / max(aspect, 1e-3), 1.0);
	float env = flareReach(f.edge, reach);
	vec3 light = vec3(0.0);

	if (env > 0.0)
	{
		vec2 hc = f.pos * (1.0 - clamp(haloPull, 0.0, 1.0));
		float hr = length((f.pos - hc) * squash);
		vec2 hd = (f.here - hc) * squash;
		float dist = length(hd);
		float tex = mix(1.0, 0.2 + 1.6 * flareAngularNoise(atan(hd.y, hd.x), max(floor(scratchDensity), 3.0)), clamp(scratch, 0.0, 1.0));
		float grow = smoothstep(0.0, 0.25, hr);   // ponytail: fixed fade as the ring collapses, expose if a lens needs it
		vec2 hdir = (hr > 1e-4) ? normalize((f.pos - hc) * squash) : vec2(1.0, 0.0);
		float near = (dist > 1e-4) ? 0.5 + 0.5 * dot(hd / dist, hdir) : 1.0;
		vec3 haloLight = halo_color * ring(dist, hr, haloWidth * (1.0 + haloSide * near)) * (1.0 - haloSide * (1.0 - near));
		if (haloTex > 0.0)
		{
			haloLight = mix(haloLight, halo_color * ringImage(haloSampler, hd, hr, hdir), clamp(haloTex, 0.0, 1.0));
		}
		light += grow * tex * (haloAmount * flareReach(f.edge, haloReach) * haloLight
			+ outerAmount * rainbow(dist, hr + outerGap, haloWidth) * ring(dist, hr + outerGap, haloWidth));

		float cmid = 1.0 - clamp(abs(f.pos.x) / f.halfSize.x, 0.0, 1.0);
		vec2 cd = (f.here - flareMirror(f, crescentK)) * squash
			/ vec2(1.0 + crescentWiden * cmid, max(1.0 - crescentFlat * cmid, 0.05));
		float cdist = length(cd);
		float off = clamp(clamp(f.edge, 0.0, 1.0) * clamp(abs(crescentOpen), 0.0, 1.0) * (1.0 + crescentCut), 0.0, 1.0);
		vec2 axis = (length(f.pos) > 1e-4) ? normalize(f.pos * squash / vec2(1.0 + crescentWiden * cmid, 1.0)) : vec2(1.0, 0.0);
		float side = 0.5 + 0.5 * sign(crescentOpen + 1e-6) * dot(cd / max(cdist, 1e-4), axis);   // 1 on the open side
		vec3 cc = mix(crescent_color, rainbow(cdist, crescentRadius, crescentWidth), clamp(crescentSpectrum, 0.0, 1.0));
		vec3 cl = cc * ring(cdist, crescentRadius, crescentWidth);
		if (crescentTex > 0.0)
		{
			// Light_Rim: arc of a circle of radius 0.73 centred 0.38 left of the image centre, bulging right
			float rs = crescentRadius / 0.73;
			vec3 img = (crescentRim_flag > 0.5)
				? flareSprite(crescentSampler, vec2(abs(cd.x) / rs - 0.38, cd.y / rs))
				: ringImage(crescentSampler, cd, crescentRadius, axis);
			cl = mix(cl, crescent_color * img, clamp(crescentTex, 0.0, 1.0));
		}
		cl = mix(cl, vec3(dot(cl, vec3(0.333))), clamp(crescentDesat, 0.0, 1.0));
		float cgate = (crescentGate > 0.0) ? smoothstep(crescentGate - 0.1, crescentGate, f.edge) : 1.0;
		light += crescentAmount * cgate * cl * mix(1.0, smoothstep(0.3 + 0.2 * crescentCut, 1.0, side), off);
		light *= env;
	}

	float renv = (f.edge - ripplePeak) / max(rippleSpread, 1e-3);
	renv = exp(-renv * renv);
	if (renv > 1e-3)
	{
		float rdist = length((f.here - flareMirror(f, rippleK)) * squash);
		float n = max(rippleCount, 1.0);
		float rr = max(rippleRadius, 1e-4);
		// broad bands, each red -> violet across its width; the colour wraps in the dark gap between bands
		float waves = 0.5 + 0.5 * cos(6.2831853 * n * rdist / rr);
		float body = (1.0 - smoothstep(0.85 * rr, rr, rdist)) * smoothstep(0.9 * rippleInner * rr, rippleInner * rr, rdist);
		vec3 rc = mix(ripple_color, flareSpectrum(clamp((fract(n * rdist / rr + 0.5) - 0.15) / 0.7, 0.0, 1.0)), clamp(rippleSpectrum, 0.0, 1.0));
		vec2 rdir = (length(f.pos) > 1e-4) ? normalize(f.pos * squash) : vec2(1.0, 0.0);
		vec2 rq = (f.here - flareMirror(f, rippleK)) * squash;
		float far = (rdist > 1e-4) ? 0.5 - 0.5 * dot(rq / rdist, rdir) : 1.0;
		float brk = 1.0;
		if (rippleBreak > 0.0)
		{
			vec2 ld = f.here - f.pos;
			float a = atan(ld.y, ld.x);
			brk = clamp(1.0 + 1.5 * rippleBreak * (1.2 * flareAngularNoise(a, rayCount) + 0.8 * flareAngularNoise(a, floor(0.31 * rayCount)) - 1.0), 0.0, 2.0);
		}
		vec3 rband = rc * smoothstep(0.1, 0.7, waves);
		if (rippleTex > 0.0)
		{
			float rband1 = floor(n * rdist / rr + 0.5);
			float rrot = rippleSpin * f.pos.x * (1.0 - 0.5 * mod(rband1, 2.0));
			vec2 rimg = rq / max(rdist, 1e-4) * mix(0.62, 0.95, fract(n * rdist / rr + 0.5));
			rimg = vec2(cos(rrot) * rimg.x - sin(rrot) * rimg.y, sin(rrot) * rimg.x + cos(rrot) * rimg.y);
			rband = mix(rband, ripple_color * flareSprite(rippleSampler, rimg), clamp(rippleTex, 0.0, 1.0));
		}
		light += rippleAmount * renv * rband * body * (0.4 + 0.6 * rdist / rr) * (1.0 - rippleSide * smoothstep(0.5, 0.9, 1.0 - far)) * brk;
	}

	if (birdAmount > 0.0 && env > 0.0)
	{
		vec2 up = (length(f.pos) > 1e-4) ? normalize(f.pos * vec2(1.0, birdTilt)) : vec2(0.0, 1.0);
		vec2 bd = f.here - f.pos;
		float bxs = dot(bd, vec2(up.y, -up.x));
		float bx = abs(bxs);
		float by = dot(bd, up);
		float bw = max(birdSpan, 1e-3);
		float ba = 0.45 * bw;
		// the wings' meeting point rounds off and lifts from the light into the flat bridge as the light nears the
		// middle (e: 0 sharp V in the core, 2 almost flat)
		float be = 2.0 * clamp(birdFlat, 0.0, 1.0) * (1.0 - smoothstep(0.0, 0.6, abs(f.pos.x) / f.halfSize.x));
		float h = birdProfile(bx, ba, bw, be);
		float dh = (birdProfile(bx + 0.002, ba, bw, be) - birdProfile(max(bx - 0.002, 0.0), ba, bw, be)) / (bx + 0.002 - max(bx - 0.002, 0.0));
		float bdist = (by - h) / sqrt(1.0 + dh * dh);
		float bbrk = clamp(birdBreak, 0.0, 1.0);
		float bsoft = clamp(birdSoft, 0.0, 1.0);
		float bseed = (bxs < 0.0) ? 0.0 : 37.0;   // each wing its own pattern, fixed on the wing
		float bwid = max(birdWidth, 1e-4) * (1.0 + bbrk * (flareNoise(bx * 9.0 + bseed + 5.0) - 0.5));
		float bline = exp(-bdist * bdist / (bwid * bwid));
		float bglow = exp(-bdist * bdist / (9.0 * bwid * bwid));
		float bg = mix(bline, 0.45 * bline + 0.35 * bglow, bsoft)
			* mix(1.0, 0.25 + 1.3 * flareNoise(bx * 6.0 + bseed) * flareNoise(bx * 17.0 + bseed + 11.0), bbrk);
		vec3 bc = mix(bird_color, flareSpectrum(clamp(0.5 - 0.5 * bdist / (bwid * (1.0 + 1.5 * bsoft)), 0.0, 1.0)), clamp(birdSpectrum, 0.0, 1.0));
		light += birdAmount * env * bc * bg * (1.0 - smoothstep(0.5 * bw, bw, bx));
	}

	if (liveAmount > 0.0)
	{
		vec2 la = liveScale * f.here + vec2(liveSlide * f.pos.x, 0.0);
		vec2 lb = 1.7 * liveScale * f.here - vec2(1.3 * liveSlide * f.pos.x, -0.37);
		float t = texture(liveSampler, abs(mod(la, 2.0) - 1.0)).r + texture(liveSampler, abs(mod(lb, 2.0) - 1.0)).g;
		light *= mix(1.0, t, clamp(liveAmount, 0.0, 1.0));
	}
	FragColor = vec4(flareScreen(src.rgb, light * f.color * f.vis), src.a);
}
