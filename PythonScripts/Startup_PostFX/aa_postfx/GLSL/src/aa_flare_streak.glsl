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
