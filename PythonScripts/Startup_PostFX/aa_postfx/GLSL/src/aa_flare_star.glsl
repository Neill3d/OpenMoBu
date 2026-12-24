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
