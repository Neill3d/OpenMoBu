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

// ---- generated by make_flares.py from GLSL/src/aa_flare_ghosts.glsl ----

// AA Flare: Ghost Chain (catalogue D, G, B2). Discs and rings on the line from the light through the
// frame centre, each at its mirror position k (see flareMirror): they pivot on the centre, spread out
// when the light is near an edge and collapse when it reaches the centre.
//   ghost1-4  hand-placed ghosts: k, size, colour, ring (0 filled disc, 1 outline only)
//             Statera: violet disc, pink ring, orange ring, teal dot. Supreme Radiance: blue disc, red dot.
//             Lomo Anamorphic: one big outlined oval (aspect 1.6) at k = 1.
//   chain     up to 12 random ghosts between kMin and kMax, coloured between chainA and chainB
//             (Wiped Ghost Chain: 12 amber / violet; primes: 2-5)
// aspect stretches every ghost horizontally (> 1, anamorphic ovals) or vertically (< 1, Orion SF).
// rimSpectrum adds a rainbow rim (iridescent coatings).
// Textures: connect an image to ghost<N>Sampler / chainSampler (textures/iris_*.png)
// and raise ghost<N>Tex / chainTex: 0 = drawn shape, 1 = the texture, tinted by the ghost colour and
// stretched to the ghost size and aspect. fringe splits red / blue like lateral chromatic aberration.
//
// Timing (edge units, see the core): ghosts are full while the light is within `gate` of the centre and
// fade out over gateFade beyond it. gate 0.66 = only in the middle two thirds (rule 6), 1.0 = the whole
// crossing, 1.2 = a beat before entry (Wiped Ghost Chain).

uniform float gate;
uniform float gateX;         // 1: the gate measures only the horizontal distance from the centre (Orion SF tall oval:
                             // with the light high in frame the edge never drops below its height)
uniform float gateFade;
uniform float gateIn;        // > 0: ghosts only while the light is beyond this (gate distance), fading in over gateFade below it
                             // (Wiped Ghost Chain big disc, alive only while the light is off screen)
uniform float darken;        // > 0: the layer darkens what is under it instead of adding light (Kowa dark ellipse, placed
                             // after the veil lift it cuts and before the core): image x (1 - darken x ghost brightness)
uniform float aspect;
uniform float shiftY;       // frame heights added to every ghost's y (Xelmus bottom glint -0.67: on the bottom edge under the light)
uniform float shiftX;       // frame heights added to every ghost's x (Ultra Panatar II tilted oval -0.28)
// realistic ghosts: an image multiplied over each ghost, travelling with it and fitted to it (iris_messy.png: uneven
// tone, irregular fading rim), and a gradient across it toward the frame centre (shade 0 off, 1 = dark on the light's side)
uniform sampler2D dirtSampler;
uniform float dirtAmount;
uniform float dirtGain;
// live (Ultra Vista band): a seamless grey image (0.5 = no change, ghost_matter) multiplied over every ghost of the layer, looked up
// twice at different scales sliding in opposite directions along x as the light moves, so the clumps keep changing
uniform sampler2D liveSampler;
uniform float liveAmount;     // 0 off, 1 = from 0x to 2x
uniform float liveScale;      // repeats across the ghost
uniform float liveSlide;      // image widths per frame height of the light's x
uniform float shade;
uniform float sizeEdge;      // ghosts get bigger away from the middle: size x (1 + sizeEdge * gate distance) (Statera 5.8: tiny
                             // and bright in the middle, big rimmed ovals near the edges)
uniform float sizeZero;      // > 0: instead, ghosts shrink to nothing at this gate distance, full size at 1 and growing on outside it
                             // (Ultra Vista band: shrinks into a dash ahead of the light as it comes in)
uniform float tiltSpin;      // degrees of extra tilt per frame height of the light's x (Statera -38: they lean with the light)
uniform float tilt;
uniform float mirrorSide;     // 1: the ghost flips left / right with the light's side: drawn for the right, a true mirror on the left (Lomo top wedge)
uniform float pairOffset;    // > 0: every ghost drawn twice side by side, this far apart across its axis (Panavision G
                             // bar pairs by the core), frame heights
uniform float tiltTravel;    // 1: ghosts travel along their tilted axis (y follows x at the tilt angle from the light)          // degrees counter-clockwise: rotates every ghost of the layer (Ultra Panatar II tilted oval -5)
uniform float softness;      // edge softness, fraction of the radius
uniform float ringWidth;     // outline thickness, fraction of the radius
uniform float rimSpectrum;
uniform float fringe;        // 0 none, 0.05 = blue 5% bigger than red
uniform float growY;         // ghosts get this much taller as the light nears the centre (gate distance, see gateX):
                             // Orion SF band pills thicken in the middle
// wipe (Orion SF): instead of fading, ghosts are cut by a copy of themselves that slides off them, like aperture
// vignetting: only the overlap shows (a sliver, then a crescent, then the whole ghost). Fully shown up to wipeStart
// (gate distance, see gateX), gone at wipeStart + wipeRange. The copy slides wipeAngle degrees below the
// horizontal, toward the light's side. 0 wipeRange = off.
uniform float wipeStart;
uniform float wipeRange;
uniform float wipeAngle;
uniform float wipeScreen;     // 1: wipeAngle is a fixed screen direction (degrees counter-clockwise from right) the copy
                             // slides toward, the same on both sides (Orion SF orange disc: always cut at the lower right)
uniform float wipeMirror;     // != 0: the copy sits this many light offsets (frame centre to light) from the ghost, so it follows the
                              // mirror line instead of wipeAngle (Lomo arch: k -0.5, wipeMirror 1 puts the copy at k -1.5: a fat lens with
                              // the light high in the middle of the frame, a thin diagonal sliver at the sides)
uniform float orbit;          // > 0: the ghost rides a circle of this radius around the frame centre, on the light's bearing (Angenieux rim blob 0.85)
uniform float orbitCut;       // > 0: nothing inside this radius from the frame centre
uniform float orbitOut;       // > 0: nothing outside this one
uniform float riseX;          // frame heights of y per frame height of the light's |x|: the ghost's height changes as it crosses (Varo-Panchro -0.34)
uniform float levelY;        // 0 ghosts mirror through the centre, 1 they stay at the light's height (Hawk Class-X
                             // ghosts between the light and the centre)

uniform float ghost1Amount;
uniform vec3 ghost1_color;
uniform float ghost1K;
uniform float ghost1Size;    // radius, frame heights
uniform float ghost1Ring;
uniform sampler2D ghost1Sampler;
uniform float ghost1Tex;
uniform float ghost2Amount;
uniform vec3 ghost2_color;
uniform float ghost2K;
uniform float ghost2Size;
uniform float ghost2Ring;
uniform sampler2D ghost2Sampler;
uniform float ghost2Tex;
uniform float ghost3Amount;
uniform vec3 ghost3_color;
uniform float ghost3K;
uniform float ghost3Size;
uniform float ghost3Ring;
uniform sampler2D ghost3Sampler;
uniform float ghost3Tex;
uniform float ghost4Amount;
uniform vec3 ghost4_color;
uniform float ghost4K;
uniform float ghost4Size;
uniform float ghost4Ring;
uniform sampler2D ghost4Sampler;
uniform float ghost4Tex;

uniform float chainAmount;
uniform vec3 chainA_color;
uniform vec3 chainB_color;
uniform float chainCount;    // 0-12
uniform float kMin;
uniform float kMax;
uniform float sizeMin;       // frame heights
uniform float sizeMax;
uniform float ringChance;    // 0-1, share of the chain drawn as outlines
uniform float seed;
uniform sampler2D chainSampler;
uniform float chainTex;

// edge ghost (Laowa Nanomorph): a soft white blob with a coloured rim on its outer side, edgeInset inside the
// side edge nearest the light. While the light is within edgeRange of that edge it slides toward the light's
// height (offset edgeSlope * distance, away from the horizontal axis) and turns from a tall oval into a flat
// smear, brightening; it merges into the light as the light passes it. Not gated by `gate`.
uniform float edgeGhostAmount;
uniform vec3 edgeGhost_color;
uniform float edgeInset;     // frame heights
uniform float edgeRange;     // frame heights
uniform float edgeSlope;
uniform float edgeSize;      // frame heights, scales the blob

// caustic (Helios diamond): one shape that morphs with the light's distance from the middle (gate distance, see gateX), like a
// swimming jellyfish: a thin streak, then a four-pointed star whose outer point draws out into a tail, then a swallowtail eye whose
// cusp and tail face the frame centre, closed by a round arc outward. causticIn / causticOut: streak at and below causticIn, eye at
// causticOut, the star half way. causticWobble: the outline ripples and breathes as the light travels.
uniform float causticAmount;
uniform vec3 caustic_color;
uniform float causticK;
uniform float causticSize;    // frame heights, about the eye's half height
uniform float causticIn;
uniform float causticOut;
uniform float causticWobble;

// oval (Ultra Vista wing pairs): a long, very thin ellipse at a fixed screen angle, its two long edges drawn as a double line that
// merges into a single one where the ellipse is thinner than the line. It slides along its own axis across the core as the light
// crosses: its centre is ovalSlide x (the light's x) frame heights from the light along the axis, so it straddles the core with
// the light in the middle. Width: ovalWidthMid with the light in the middle, ovalWidth at the side edges (gate distance).
uniform float ovalAmount;
uniform vec3 oval_color;
uniform float ovalAngle;      // degrees counter-clockwise from right
uniform float ovalSlide;
uniform float ovalFrom;       // the light's x where the oval is centred on it (Xelmus violet pair -0.5)
uniform float ovalXMin;       // only while the light's x is between these, fading over 0.1 (one-sided: Xelmus)
uniform float ovalXMax;
uniform float ovalLength;     // frame heights, half the ellipse's length
uniform float ovalWidth;      // frame heights, half its width
uniform float ovalWidthMid;
uniform float ovalLine;       // frame heights, line thickness

vec3 edgeGhost(Flare f)
{
	float side = (f.pos.x >= 0.0) ? 1.0 : -1.0;
	float dist = f.halfSize.x - abs(f.pos.x);                  // light to the side edge
	float fade = (1.0 - smoothstep(0.5 * edgeRange, edgeRange, dist))
		* smoothstep(0.5 * edgeInset, 1.2 * edgeInset, dist);
	if (fade <= 0.0)
		return vec3(0.0);
	float dc = max(dist, 0.0);
	vec2 c = vec2(side * (f.halfSize.x - edgeInset), f.pos.y + sign(f.pos.y) * edgeSlope * dc);
	// flat near the light, tall far away (clip: 2.3:1 wide at 0.25 frame heights from the edge, 1:2 at 0.5)
	vec2 hs = edgeSize * vec2(max(1.3 - 1.2 * dc, 0.3), max(4.2 * dc - 0.6, 0.3));
	vec2 q = (f.here - c) / hs;
	float d = length(q);
	if (d >= 1.0)
		return vec3(0.0);
	float rim = smoothstep(0.0, 0.7, d) * clamp(0.3 + 1.2 * q.x * side, 0.0, 1.0);
	float fall = (1.0 - d * d) * (1.0 - d * d);
	return mix(vec3(1.0), 1.5 * edgeGhost_color, rim) * fall * fade * mix(1.0, 0.6, clamp(dc / edgeRange, 0.0, 1.0));
}

vec3 caustic(Flare f, float ge)
{
	vec2 m = flareMirror(f, causticK);
	vec2 o = (length(m) > 1e-4) ? normalize(m) : vec2(1.0, 0.0);   // away from the frame centre
	vec2 d = f.here - m;
	float s = smoothstep(causticIn, causticOut, ge);
	float a = clamp(2.0 * s, 0.0, 1.0);   // streak to star
	float b = clamp(2.0 * s - 1.0, 0.0, 1.0);   // star to eye, which opens up to twice the size
	vec2 q = vec2(dot(d, o), o.x * d.y - o.y * d.x) / max(causticSize * (1.0 + b), 1e-4);
	if (dot(q, q) > 9.0)
		return vec3(0.0);
	float t = 9.0 * f.pos.x;   // phase of the swim
	float ang = atan(q.y, q.x);
	float wob = 1.0 + causticWobble * (sin(3.0 * ang + t) + 0.6 * sin(5.0 * ang - 1.7 * t));
	float h = mix(mix(0.08, 0.55, a), 0.8, b) * (1.0 + 0.5 * causticWobble * sin(1.3 * t));
	float lenIn = mix(mix(1.2, 0.75, a), 1.15, b);
	float lenOut = mix(mix(1.2, 1.5, a), 0.45, b);
	float p = (q.x > 0.0) ? mix(mix(2.0, 0.67, a), 1.8, b) : mix(2.0, 0.67, a);
	vec2 u = abs(vec2(q.x / ((q.x > 0.0) ? lenOut : lenIn), q.y / h)) / wob;
	float e = pow(pow(u.x, p) + pow(u.y, p), 1.0 / p) - 1.0;   // 0 on the outline
	float body = 1.0 - smoothstep(-0.2, 0.08, e);
	float line = exp(-e * e / 0.012);
	float fill = mix(1.0, mix(0.6, 0.3, b), a);
	// a tail off the outer point for the star, off the inner cusp for the eye
	float tailOut = a * (1.0 - b) * exp(-q.y * q.y / 0.0006) * step(0.0, q.x) * (1.0 - smoothstep(lenOut, lenOut + 1.0, q.x));
	float tailIn = b * exp(-q.y * q.y / 0.0004) * step(q.x, 0.0) * (1.0 - smoothstep(lenIn, lenIn + 0.7, -q.x));
	float glow = 0.25 * exp(-dot(q, q) / 0.4);
	return caustic_color * (body * fill + 0.5 * line * mix(0.3, 1.0, a) + 0.7 * (tailOut + tailIn) + glow);
}

vec3 oval(Flare f, float ge)
{
	float a = radians(ovalAngle);
	vec2 axis = vec2(cos(a), sin(a));
	float len = max(ovalLength, 1e-3);
	vec2 d = f.here - (f.pos + ovalSlide * (f.pos.x - ovalFrom) * axis);
	float u = dot(d, axis) / len;
	if (abs(u) > 1.0)
		return vec3(0.0);
	float v = abs(axis.x * d.y - axis.y * d.x);
	float hw = mix(ovalWidthMid, ovalWidth, clamp(ge, 0.0, 1.0)) * sqrt(1.0 - u * u);
	float lw = max(ovalLine, 1e-4);
	float lines = exp(-pow((v - hw) / lw, 2.0));
	return oval_color * lines * (1.0 - smoothstep(0.5, 1.0, abs(u))) * smoothstep(ovalXMin, ovalXMin + 0.1, f.pos.x) * (1.0 - smoothstep(ovalXMax - 0.1, ovalXMax, f.pos.x));
}

vec3 drawnGhost(float d, vec3 color, float ring)
{
	float soft = clamp(softness, 0.01, 1.0);
	float disc = 1.0 - smoothstep(1.0 - soft, 1.0, d);
	float rw = clamp(ringWidth, 0.01, 1.0);
	float rim = smoothstep(1.0 - rw - 0.5 * soft, 1.0 - 0.5 * rw, d);
	vec3 c = mix(color, flareSpectrum(clamp((d - 1.0 + rw) / rw, 0.0, 1.0)), clamp(rimSpectrum, 0.0, 1.0) * rim);
	return c * disc * mix(1.0, rim, clamp(ring, 0.0, 1.0));
}

float gGrow = 1.0;
float gPosX = 0.0;
float gScale = 1.0;
vec2 gToLight = vec2(0.0);
vec2 gWipe = vec2(0.0);   // centre of the sliding copy, in ghost radii
vec2 gWipeMirror = vec2(0.0);   // the same from wipeMirror, in frame heights

// one ghost from q (this pixel relative to the ghost centre, already rotated by tilt, frame heights)
vec3 ghostPlain(vec2 q, float size, vec3 color, float ring, sampler2D tex, float texMix)
{
	q = vec2(q.x / max(aspect, 1e-3), q.y / gGrow) / max(size * gScale, 1e-4);   // -1..1 across the ghost
	float d = length(q);
	if (d > 1.0 + 2.0 * abs(fringe))
		return vec3(0.0);
	float wm = 1.0;
	if (wipeRange > 0.0 || wipeMirror != 0.0)
		wm = 1.0 - smoothstep(1.0 - clamp(softness, 0.05, 1.0) * 0.5, 1.0,
			length(q - gWipe - vec2(gWipeMirror.x / max(aspect, 1e-3), gWipeMirror.y / gGrow) / max(size * gScale, 1e-4)));
	vec3 drawn = (d > 1.0) ? vec3(0.0) : drawnGhost(d, color, ring) * wm;
	if (texMix <= 0.0)
		return drawn;
	// one lookup per channel, at slightly different scales: lateral chromatic aberration
	vec3 t;
	t.r = texture(tex, clamp(0.5 + 0.5 * q, 0.0, 1.0)).r;
	t.g = texture(tex, clamp(0.5 + 0.5 * q / (1.0 + fringe), 0.0, 1.0)).g;
	t.b = texture(tex, clamp(0.5 + 0.5 * q / (1.0 + 2.0 * fringe), 0.0, 1.0)).b;
	return mix(drawn, t * color * wm, clamp(texMix, 0.0, 1.0));
}

vec3 ghostShape(vec2 q, float size, vec3 color, float ring, sampler2D tex, float texMix)
{
	vec3 c = ghostPlain(q, size, color, ring, tex, texMix);
	if (dirtAmount <= 0.0 && shade <= 0.0 && liveAmount <= 0.0)
		return c;
	vec2 u = vec2(q.x / max(aspect, 1e-3), q.y / gGrow) / max(size * gScale, 1e-4);
	if (dirtAmount > 0.0)
		c *= mix(1.0, dirtGain * dot(texture(dirtSampler, clamp(0.5 + 0.5 * u, 0.0, 1.0)).rgb, vec3(0.333)), clamp(dirtAmount, 0.0, 1.0));
	if (liveAmount > 0.0)
	{
		vec2 a = liveScale * u + vec2(liveSlide * gPosX, 0.0);
		vec2 b = 1.7 * liveScale * u - vec2(1.3 * liveSlide * gPosX, -0.37);
		float t = texture(liveSampler, abs(mod(a, 2.0) - 1.0)).r + texture(liveSampler, abs(mod(b, 2.0) - 1.0)).g;
		c *= mix(1.0, t, clamp(liveAmount, 0.0, 1.0));
	}
	if (shade > 0.0)
		c *= 1.0 - clamp(shade, 0.0, 1.0) * clamp(0.5 + 0.5 * dot(u, gToLight), 0.0, 1.0);
	return c;
}

vec3 ghost(Flare f, float k, float size, vec3 color, float ring, sampler2D tex, float texMix)
{
	vec2 m = flareMirror(f, k);
	m.y = mix(m.y, f.pos.y, levelY) + riseX * abs(f.pos.x);
	if (orbit > 0.0)
		m = orbit * gToLight;
	m.x += (mirrorSide > 0.5 && f.pos.x < 0.0) ? -shiftX : shiftX;
	m.y += shiftY;
	if (tiltTravel != 0.0)   // 0 * tan(-90 degrees) is NaN
		m.y += tiltTravel * tan(radians(tilt)) * (m.x - f.pos.x);
	vec2 q = f.here - m;
	float lx = f.pos.x;
	if (mirrorSide > 0.5 && lx < 0.0)
	{
		q.x = -q.x;
		lx = -lx;
	}
	if (tilt != 0.0 || tiltSpin != 0.0)
	{
		float ta = radians(tilt + tiltSpin * lx);
		q = vec2(cos(ta) * q.x + sin(ta) * q.y, cos(ta) * q.y - sin(ta) * q.x);
	}
	if (pairOffset <= 0.0)
		return ghostShape(q, size, color, ring, tex, texMix) * ((orbitCut > 0.0) ? smoothstep(orbitCut - 0.01, orbitCut + 0.01, length(f.here)) : 1.0)
			* ((orbitOut > 0.0) ? 1.0 - smoothstep(orbitOut - 0.03, orbitOut + 0.03, length(f.here)) : 1.0);
	// two parallel copies side by side, pairOffset apart across the ghost's long axis
	vec2 po = vec2(0.0, 0.5 * pairOffset);
	return ghostShape(q - po, size, color, ring, tex, texMix) + ghostShape(q + po, size, color, ring, tex, texMix);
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
	float ge = (gateX > 0.5) ? abs(f.pos.x) / f.halfSize.x : f.edge;
	float env = 1.0 - smoothstep(gate, gate + max(gateFade, 1e-3), ge);
	if (gateIn > 0.0)
		env *= smoothstep(gateIn - max(gateFade, 1e-3), gateIn, ge);
	gPosX = f.pos.x;
	gGrow = 1.0 + growY * (1.0 - clamp(ge, 0.0, 1.0));
	gScale = (sizeZero > 0.0) ? max((ge - sizeZero) / max(1.0 - sizeZero, 1e-3), 0.02) : 1.0 + sizeEdge * clamp(ge, 0.0, 1.0);
	gToLight = (length(f.pos) > 1e-4) ? normalize(f.pos) : vec2(0.0);
	if (wipeRange > 0.0)
	{
		float wa = radians(wipeAngle);
		vec2 wd = (wipeScreen > 0.5) ? vec2(cos(wa), sin(wa)) : vec2(sign(f.pos.x) * cos(wa), -sin(wa));
		gWipe = 2.0 * clamp((ge - wipeStart) / wipeRange, 0.0, 1.0) * wd;
	}
	gWipeMirror = wipeMirror * f.pos;
	vec3 edge = (edgeGhostAmount > 0.0) ? edgeGhostAmount * edgeGhost(f) : vec3(0.0);
	if (env <= 0.0)
	{
		FragColor = vec4(flareScreen(src.rgb, edge * f.color * f.vis), src.a);
		return;
	}

	vec3 light = ghost1Amount * ghost(f, ghost1K, ghost1Size, ghost1_color, ghost1Ring, ghost1Sampler, ghost1Tex)
		+ ghost2Amount * ghost(f, ghost2K, ghost2Size, ghost2_color, ghost2Ring, ghost2Sampler, ghost2Tex)
		+ ghost3Amount * ghost(f, ghost3K, ghost3Size, ghost3_color, ghost3Ring, ghost3Sampler, ghost3Tex)
		+ ghost4Amount * ghost(f, ghost4K, ghost4Size, ghost4_color, ghost4Ring, ghost4Sampler, ghost4Tex);

	int n = int(clamp(chainCount, 0.0, 12.0) + 0.5);
	for (int i = 0; i < 12; ++i)
	{
		if (i >= n)
			break;
		float h = float(i) * 6.0 + seed * 101.0;
		float s = flareHash(h + 2.0);
		light += chainAmount * (0.4 + 0.6 * flareHash(h + 5.0))
			* ghost(f, mix(kMin, kMax, flareHash(h + 1.0)), mix(sizeMin, sizeMax, s * s),
			        mix(chainA_color, chainB_color, flareHash(h + 3.0)), step(flareHash(h + 4.0), ringChance),
			        chainSampler, chainTex);
	}

	if (causticAmount > 0.0)
		light += causticAmount * caustic(f, ge);
	if (ovalAmount > 0.0)
		light += ovalAmount * oval(f, ge);

	if (darken > 0.0)
	{
		FragColor = vec4(src.rgb * (1.0 - clamp(darken * dot(light, vec3(0.333)) * env * f.vis, 0.0, 1.0)), src.a);
		return;
	}
	FragColor = vec4(flareScreen(src.rgb, (light * env + edge) * f.color * f.vis), src.a);
}
