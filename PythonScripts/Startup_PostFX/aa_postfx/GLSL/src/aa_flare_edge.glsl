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
