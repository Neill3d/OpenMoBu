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

// ---- generated by make_flares.py from GLSL/src/aa_flare_fold.glsl ----

// AA Flare: Folding Iris (Cooke Varo-Panchro).
// One round image, a ring and a wide iris, folded through the light instead of stacked shapes. For a pixel at r, phi
// around the light (phi 0 toward the frame centre) the image radius is
//     rho = | r - a cos phi |,    a = foldLinear * x + foldCubic * x^3,    x = the light's distance from the centre
// Every ring of the image with rho < a is a limacon whose inner loop hangs from the light, a cardioid at rho = a (the
// bright cusp), a plain closed curve above. So as the light comes in, a falls and the inner loop is pulled into the core
// while the iris comes out of it; as it leaves, the same motion runs backward.
// The ring's inner loop and outer curve are the same ring: the thick crescent and the thin ring of the lens.
// Far from the light (foldFarIn to foldFarOut) a goes to x, so rings end up centred on the frame. Once a is small the
// limacon's dent would show, so rho goes over to plain circles around the point a from the light.
// The iris is brighter where it is squeezed toward the light: rho / r, up to gainMax.

uniform float foldLinear;
uniform float foldCubic;
uniform float foldRoundIn;     // a at which rho goes over from plain circles to the fold; both 0: always the fold
uniform float foldRoundOut;
uniform float foldFarIn;       // frame heights from the light
uniform float foldFarOut;
uniform float gainMax;

uniform float irisAmount;
uniform sampler2D irisSampler;
uniform float irisSize;        // outer radius, frame heights
uniform float irisInner;       // inner radius, frame heights; everything under it is darkened by darkAmount
uniform float irisSoft;
uniform float irisBase;        // brightness with the light far out, full from irisFadeIn to the centre,
uniform float irisFadeIn;      // irisBase from irisFadeOut on (light's distance from the centre, frame heights)
uniform float irisFadeOut;
uniform sampler2D flowSampler;  // colours multiplied over the iris (0.5 = no change), sliding along its streaks: they
uniform float flowAmount;       // move outward as the light comes in and back inward as it leaves
uniform float flowTravel;       // frame heights of image per frame height of the light's |x|
uniform float flowSpin;         // radians per frame height of the light's x

uniform float coreAmount;      // white disc through the light, diameter a (the fold's rho 0 curve), glowing out to coreOut: the bloom sits
uniform vec3 core_color;       // ahead of the light in the middle and pinches into it near the sides (Angenieux)
uniform float coreIn;
uniform float coreOut;
uniform float coreBase;        // brightness with the light far out, over irisFadeIn to irisFadeOut
uniform float coreTaper;       // 0-1: with the light far out the bloom fades away from the light, an egg instead of a disc
uniform float coreSqueeze;     // with the light far out the egg is this much narrower, and nothing shows behind the light
uniform vec3 coreGlow_color;   // around the white centre
uniform float coreGlowOut;     // reach of that glow
uniform float irisLoop;        // 0: no iris on the fold's inner loop (it would show as a hard disc inside the bloom)
uniform float irisFromLight;   // 1: the iris's streaks fan from the light instead of the frame centre
uniform float irisDesat;       // 0-1, toward its grey
uniform float irisClip;        // > 0: nothing outside this radius from the frame centre (the lens rim)
uniform float irisFall;        // > 0: the iris dims away from the light: 1 / (1 + irisFall r^2)
uniform float coneAmount;      // rays on straight lines through the light, sliding along them as the light moves: the core swallows them on the
uniform vec3 cone_color;       // frame centre's side and spits them out toward the corner, and takes them back on the way out (Angenieux)
uniform float coneHalf;        // half the cone's width, radians
uniform float coneSoft;
uniform float coneArm;         // bright edges of the cone, behind the light
uniform float coneRays;        // how many rays
uniform float coneDash;        // how broken up along their length
uniform float coneTravel;      // frame heights of ray per frame height of the light's distance from the centre
uniform float coneFall;        // they dim away from the light: 1 / (1 + coneFall r^2)
uniform float coneFadeIn;      // on from coneFadeOut, off under coneFadeIn (light's distance from the centre)
uniform float coneFadeOut;
uniform float coneRim;         // nothing outside this radius from the frame centre
uniform float plecAmount;      // the plectrum, carried by the cone (needs coneAmount): its round head rides the rim on the light's bearing, its tail follows
uniform vec3 plec_color;       // at plecTail of that angle, so it starts as a drop out of the core and stretches into a leaf along the rim, then melts into it
uniform float plecSize;        // head radius with the light in the middle
uniform float plecTail;
uniform float plecTailRadius;
uniform float plecHeadIn;      // head's radius from the frame centre with the light far out and in the middle
uniform float plecHeadOut;
uniform float plecDrop;        // with the light far out the tail is on the head's bearing, at this share of the head's radius, pointing at the bloom
uniform float plecCut;         // cut by the ring at this radius with the light in the middle
uniform float plecCutOut;      // and this one with it far out
uniform float plecShift;       // the ring's centre, in x the light's position against it (its ghost k)
uniform float plecFringe;      // chromatic edge: yellow on the side facing the light, blue on the far side
uniform float plecFringeWidth;
uniform float plecSoft;
uniform float plecGrain;       // how much the cone's rays show in it
uniform float plecMeltIn;      // gone between these bearings of the light (radians above the horizontal)
uniform float plecMeltOut;
uniform sampler2D matterSampler;   // seamless clouds (ghost_matter): red the matter, green and blue how it is warped
uniform float matterAmount;    // the large disc as living matter: clouds fanning from the light, two layers crossing as it moves, one warping the other
uniform vec3 matter_color;
uniform float matterRadius;    // the disc, around the ring's centre
uniform float matterSoft;
uniform float matterShift;     // the ring's centre, in x the light's position against it (its ghost k)
uniform float matterDepth;     // 0: even, 1: full contrast
uniform float matterFan;       // clouds around the light
uniform float matterLen;       // and along its rays
uniform float matterTravel;    // sliding along the rays per frame height of the light's distance from the centre
uniform float matterSpin;      // sliding around the light per frame height of the light's x
uniform float matterWarp;
uniform sampler2D plecSampler;    // the plectrum's grain (ghost_sparkle)
uniform float plecMatter;      // the plectrum's own grain, sliding along it toward the corner (needs plecSampler)
uniform float plecScale;
uniform float plecTravel;
uniform float diffractAmount;  // one rainbow field over the matter and the plectrum, so their colours run into each other (needs matterSampler)
uniform float diffractBands;   // rainbows per frame height away from the light
uniform float diffractTravel;  // sliding outward per frame height of the light's distance from the centre
uniform float diffractNoise;   // bands bent by the clouds
uniform float rimAmount;       // bright line on the iris's inner edge, where it is squeezed: the cusp
uniform vec3 rim_color;
uniform float rimWidth;

uniform float darkAmount;
uniform float fillAmount;      // glow inside the iris's inner edge, stronger toward the light
uniform vec3 fill_color;

uniform float ringAmount;      // on its outer curve
uniform float ringLoop;        // x ringAmount on its inner loop
uniform float ringRadius;
uniform float ringWidth;
uniform float ringDesat;       // 0-1, toward white
uniform float ringFadeIn;      // the outer curve comes in as the light's distance from the centre falls from ringFadeOut
uniform float ringFadeOut;     // to ringFadeIn (frame heights)
uniform float ringLoopFade;    // the inner loop's tips stop this share of its length short of the light with the light far out, and reach it by the middle
uniform float ringLoopMin;     // the inner loop shows once a passes this (frame heights; Varo-Panchro 0.33),
uniform float ringLoopSoft;    // fully over this much more (0.09)
uniform float ringReach;       // > 0: the ring fades out this far from the light (frame heights; Konica arcs)
uniform float ringOuterOff;    // > 0: the outer curve is gone with the light nearer the centre than this (Konica seagull),
uniform float ringOuterFade;   // fading over this much (0.05)
uniform float ringLoopWidth;   // x ringWidth on the inner loop
uniform float ringBurn;        // 0-1: the middle of the inner loop's band burns to pale gold
uniform float ringInner;       // streaky blue glow just inside the inner loop
uniform float ringFar;         // brightness of the inner loop at its far point, 1 at the shoulders
uniform float ringRagged;      // frame heights: the inner loop's edge wavers, most at the far point
uniform float fringeAmount;    // faint repeats of the rainbow outside the inner loop
uniform float fringeWidth;     // of one repeat
uniform float fringeDensity;   // ragged streaks around the circle

// a seamless image without relying on the texture's wrap mode; mirrored so the derivatives stay continuous at the joins
float flareMatter(vec2 uv, vec2 warpUv, float warp)
{
	vec2 w = texture(matterSampler, abs(mod(warpUv, 2.0) - 1.0)).gb - 0.5;
	return texture(matterSampler, abs(mod(uv + warp * w, 2.0) - 1.0)).r;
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
	vec2 z = f.here - f.pos;
	float r = max(length(z), 1e-4);
	float x = length(f.pos);
	vec2 d = (x > 1e-4) ? -f.pos / x : vec2(0.0, -1.0);
	float a = mix(foldLinear * x + foldCubic * x * x * x, x, smoothstep(foldFarIn, foldFarOut, r));
	float s = r - a * dot(z, d) / r;       // < 0 on the inner loop
	float rho = (foldRoundOut > 0.0) ? mix(length(z - a * d), abs(s), smoothstep(foldRoundIn, foldRoundOut, a)) : abs(s);
	float gain = min(rho / r, gainMax);

	float fade = mix(irisBase, 1.0, 1.0 - smoothstep(irisFadeIn, irisFadeOut, x));
	float inside = 1.0 - smoothstep(irisInner, irisInner + irisSoft, rho);
	float h = length(f.here);
	vec2 dir = (h > 1e-4) ? f.here / h : vec2(1.0, 0.0);
	if (irisFromLight > 0.5)
		dir = z / r;
	vec3 iris = texture(irisSampler, clamp(0.5 + 0.5 * dir * rho / max(irisSize, 1e-3), 0.0, 1.0)).rgb;
	float fa = flowSpin * f.pos.x;
	vec2 fdir = vec2(cos(fa) * dir.x - sin(fa) * dir.y, sin(fa) * dir.x + cos(fa) * dir.y);
	vec3 flow = texture(flowSampler, clamp(0.5 + 0.5 * fdir * (rho + flowTravel * abs(f.pos.x)) / (2.0 * max(irisSize, 1e-3)), 0.0, 1.0)).rgb;
	iris *= mix(vec3(1.0), 2.0 * flow, clamp(flowAmount, 0.0, 1.0));
	iris = mix(iris, vec3(dot(iris, vec3(0.333))), clamp(irisDesat, 0.0, 1.0));
	iris /= 1.0 + irisFall * r * r;
	if (irisClip > 0.0)
		iris *= 1.0 - smoothstep(irisClip - 0.02, irisClip + 0.02, h);
	vec3 light = irisAmount * fade * mix(irisLoop, 1.0, smoothstep(0.0, 0.3, s)) * (1.0 - inside) * (1.0 - smoothstep(irisSize - 0.03, irisSize, rho)) * gain * iris;

	if (coreAmount > 0.0)
	{
		float side = smoothstep(irisFadeIn, irisFadeOut, x);
		float along = dot(z, d);
		vec2 cz = vec2(along - 0.5 * a, (d.x * z.y - d.y * z.x) * (1.0 + coreSqueeze * side));
		float cd = max(length(cz) - 0.5 * a, 0.0);
		float cin = coreIn * (1.0 - side);
		light += coreAmount * mix(1.0, coreBase, side)
			* (core_color * (1.0 - smoothstep(cin, coreOut, cd)) + coreGlow_color * (1.0 - smoothstep(cin, coreGlowOut, cd)))
			* (1.0 - coreTaper * side * smoothstep(0.0, 1.0, r / max(a + coreOut, 1e-3)))
			* (1.0 - side * (1.0 - smoothstep(-0.25, 0.0, along)));
	}
	vec3 hue = vec3(1.0);   // brightness kept, colour from the rainbow
	if (diffractAmount > 0.0)
	{
		float wobble = texture(matterSampler, abs(mod(0.15 * f.here + vec2(0.1 * f.pos.x, 0.2), 2.0) - 1.0)).g - 0.5;
		vec3 spec = flareSpectrum(0.82 * abs(2.0 * fract(diffractBands * r - diffractTravel * x + diffractNoise * wobble) - 1.0));
		hue = 3.0 * spec / max(spec.r + spec.g + spec.b, 1e-3);
	}
	vec3 matterTint = mix(matter_color, dot(matter_color, vec3(0.333)) * hue, diffractAmount);
	vec3 plecTint = mix(plec_color, dot(plec_color, vec3(0.333)) * hue, 0.25 * diffractAmount);   // a quarter: it is bright enough to show it
	if (matterAmount > 0.0)
	{
		float round_ = abs(atan(d.x * z.y - d.y * z.x, dot(z, d))) / 3.1415926;
		float out_ = sqrt(r);
		float cloud = flareMatter(vec2(matterFan * round_ + matterSpin * f.pos.x, matterLen * out_ - matterTravel * x),
			vec2(1.7 * matterFan * round_ - 1.3 * matterSpin * f.pos.x + 0.37, 1.3 * matterLen * out_ + 0.6 * matterTravel * x), matterWarp);
		light += matterAmount * matterTint * (1.0 + 2.0 * matterDepth * (cloud - 0.5)) * (1.0 - smoothstep(matterRadius - matterSoft, matterRadius + matterSoft, length(f.here + matterShift * f.pos)));
	}
	if (coneAmount > 0.0)
	{
		float q = dot(z, d);
		float w = d.x * z.y - d.y * z.x;
		float psi = (q >= 0.0) ? atan(w, q) : atan(-w, -q);   // the same angle on both sides of the light: a ray stays on its line through the core
		float n = max(floor(coneRays), 3.0);
		float slot = (psi / 3.1415926 + 0.5) * n;
		float seed = flareHash(floor(slot) + 3.0);     // each ray is its own line, broken up at its own place
		float bundle = flareAngularNoise(2.0 * psi, floor(0.2 * n));
		float dash = flareAngularNoise(coneDash * (sign(q) * r - coneTravel * x) + 40.0 * seed, 9.0);
		float rays = (0.45 + 1.1 * bundle * bundle) * (0.3 + 1.4 * seed * dash) * sin(3.1415926 * fract(slot));
		float edgeAngle = (abs(psi) - coneHalf) / 0.03;
		light += coneAmount * cone_color * smoothstep(coneFadeIn, coneFadeOut, x) * (1.0 - smoothstep(coneRim - 0.02, coneRim + 0.02, h)) * smoothstep(0.02, 0.08, r) / (1.0 + coneFall * r * r)
			* ((1.0 - smoothstep(coneHalf - coneSoft, coneHalf + coneSoft, abs(psi))) * rays + coneArm * exp(-edgeAngle * edgeAngle) * (1.0 - smoothstep(-0.02, 0.02, q)));

		if (plecAmount > 0.0)
		{
			float th = atan(f.pos.y, abs(f.pos.x));
			float melt = smoothstep(plecMeltIn, plecMeltOut, th);
			float R = plecSize * (1.0 - smoothstep(0.38, 0.8, x)) + 1e-3;   // no sliver before it has a body
			vec2 head = mix(plecHeadOut, plecHeadIn, smoothstep(0.3, 0.75, x)) * vec2(cos(th), sin(th));
			vec2 axis = mix(plecTailRadius * vec2(cos(plecTail * th), sin(plecTail * th)), plecDrop * head, smoothstep(0.4, 0.55, x)) - head;
			float len = max(length(axis), R + 2e-3);
			axis = normalize(axis);
			vec2 local = vec2(f.here.x * sign(f.pos.x), f.here.y) - head;
			vec2 u = vec2(abs(axis.y * local.x - axis.x * local.y), dot(local, axis));
			float tb = R / len;
			float ta = sqrt(1.0 - tb * tb);
			float k = dot(u, vec2(-tb, ta));   // a round head tapering to a point: an uneven capsule
			float sd = (k < 0.0) ? length(u) - R : (k > ta * len) ? length(u - vec2(0.0, len)) : dot(u, vec2(ta, tb)) - R;
			float soft = mix(plecSoft, 0.06, melt);
			float gate = (1.0 - melt) * smoothstep(0.01, 0.04, R) * (1.0 - smoothstep(-0.01, 0.01, length(f.here + plecShift * f.pos) - mix(plecCut, plecCutOut, smoothstep(0.3, 0.5, x))));
			float body = gate * (1.0 - smoothstep(-soft, soft, sd));
			vec2 flowUv = plecScale * vec2(axis.y * local.x - axis.x * local.y, dot(local, axis) + plecTravel * x);
			float cloud = (plecMatter > 0.0) ? texture(plecSampler, abs(mod(flowUv, 2.0) - 1.0)).r : 0.5;
			light = mix(light, plecAmount * plecTint * mix(1.0, rays, plecGrain) * mix(1.0, 2.0 * cloud, plecMatter), body);   // replaces the glow under it, or it turns two-tone where they overlap
			if (plecFringe > 0.0)
			{
				vec2 toLight = vec2(abs(f.pos.x), f.pos.y) - head;
				float facing = dot(local, toLight) / max(length(local) * length(toLight), 1e-4);
				float e = sd / max(plecFringeWidth, 1e-4);
				light += plecFringe * plecAmount * gate * exp(-e * e) * mix(vec3(0.25, 0.45, 1.0), vec3(1.0, 0.8, 0.25), smoothstep(-0.4, 0.4, facing));
			}
		}
	}
	float edge = (rho - irisInner) / max(rimWidth, 1e-4);
	float loop = 1.0 - smoothstep(-0.01, 0.01, s);
	light += rimAmount * rim_color * exp(-edge * edge) * smoothstep(0.9, 1.5, gain) * smoothstep(0.15, 0.4, a) * (1.0 - smoothstep(0.5, 0.75, x)) * (1.0 - loop);
	light += fillAmount * fill_color * inside * gain;

	float along = r / max(a - ringRadius, 1e-3);
	float angle = atan(d.x * z.y - d.y * z.x, dot(z, d));   // around the light, 0 toward the centre: the seam stays behind the light, and around the frame centre the streaks would pinch where the ring passes it
	float n = max(floor(fringeDensity), 3.0);
	float rag = (flareAngularNoise(angle, floor(0.15 * n)) - 0.5) + 0.5 * (flareAngularNoise(angle, n) - 0.5);
	float far = smoothstep(0.65, 1.0, along);
	float rw = max(ringWidth * mix(1.0, ringLoopWidth, loop), 1e-4);
	float band = (rho + loop * ringRagged * (0.4 + 0.6 * far) * rag - ringRadius) / rw;
	vec3 rainbow = mix(flareSpectrum(0.82 * clamp(0.5 + 0.5 * band, 0.0, 1.0)), vec3(1.0), clamp(ringDesat, 0.0, 1.0));
	float tip = ringLoopFade * smoothstep(0.5, 0.8, x);
	float loopFade = smoothstep(tip, tip + 0.1, along) * smoothstep(ringLoopMin, ringLoopMin + max(ringLoopSoft, 1e-3), a) * mix(1.0, ringFar, far);
	rainbow = mix(rainbow, vec3(1.0, 0.95, 0.8), loop * ringBurn * exp(-band * band / 0.25));
	light += ((ringReach > 0.0) ? exp(-r * r / (ringReach * ringReach)) : 1.0) * ringAmount * mix((1.0 - smoothstep(ringFadeIn, ringFadeOut, x)) * ((ringOuterOff > 0.0) ? smoothstep(ringOuterOff - max(ringOuterFade, 1e-3), ringOuterOff, x) : 1.0), ringLoop * loopFade, loop) * exp(-band * band) * rainbow;
	light += ringInner * loop * loopFade * vec3(0.1, 0.25, 0.8) * exp(-max(band - 1.0, 0.0) * rw / 0.1) * step(0.0, band) * (0.3 + 1.4 * flareAngularNoise(angle, n));
	if (fringeAmount > 0.0)
	{
		float fd = max(ringRadius - rw - rho - ringRagged * rag, 0.0) / max(fringeWidth, 1e-3);
		float echo = fract(fd);
		light += fringeAmount * (0.3 + 0.7 * far) * loop * loopFade * exp(-0.9 * fd) * 4.0 * echo * (1.0 - echo) * flareSpectrum(0.82 * (1.0 - echo)) * step(0.001, fd);
	}

	float hole = darkAmount * inside * f.vis;
	FragColor = vec4(flareScreen(src.rgb * (1.0 - clamp(hole, 0.0, 1.0)), light * f.color * f.vis), src.a);
}
