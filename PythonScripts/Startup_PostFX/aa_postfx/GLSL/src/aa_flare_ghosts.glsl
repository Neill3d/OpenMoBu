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
