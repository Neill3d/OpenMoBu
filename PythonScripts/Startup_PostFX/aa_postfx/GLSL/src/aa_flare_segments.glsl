// AA Flare: Segmented Streak (catalogue A4). A streak broken into dashes or beads that drift at
// different speeds: each segment sits at its own mirror position k (see flareMirror), picked at random
// between kMin and kMax, so segments far from k = -1 (the light) slide faster than the light and the
// ones near the centre (k = 0) hardly move. That is the parallax of Panavision B / G, Statera, Mercury,
// Lensworks Legacy, and the dashes of Ultra-Panatar II and Xelmus Apollo.
//   line      optional thin continuous streak under the segments (G-Series blue line)
//   segments  up to 16; segLength about segWidth gives beads (G-Series)
//   stack     random offset above / below the line (B-Series stacked segments)
//   tips      segment ends turn tip_color (Statera gold, G teal), or rainbow (Lensworks Legacy)
//   segSampler / segTex: an image per segment instead of the drawn dash (a dash image,
//             Caustic_*), lying along the streak, about segLength long, tinted by seg_color, every
//             other one flipped at random
//
// Timing (edge units, see the core): segments live while the light is up to `reach` outside the frame
// (A4 lenses: 0.6 = 3 s lead and tail).

uniform float reach;
uniform float streakLength;     // brightness falloff from the light, frame heights
uniform float angle;
uniform float bow;

uniform float lineAmount;
uniform vec3 line_color;
uniform float lineWidth;

uniform float segAmount;
uniform vec3 seg_color;
uniform vec3 tip_color;
uniform float tipSpectrum;      // 0 tip_color, 1 rainbow ends
uniform float segments;         // 1-16
uniform float segLength;        // frame heights
uniform float segWidth;         // frame heights
uniform float kMin;
uniform float kMax;
uniform float stack;            // frame heights
uniform float seed;
uniform float coreGap;          // frame heights: the streak dims within this distance of the light
uniform float coreGapAmount;    // 0 off, 1 gone (Panavision G 0.3 / 0.95)
uniform sampler2D segSampler;
uniform float segTex;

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

	vec2 s = flareStreakSpace(f, angle, bow);
	float len = max(streakLength, 1e-3);
	float lw = max(lineWidth, 1e-4);
	vec3 light = lineAmount * line_color * exp(-abs(s.x) / len) * exp(-s.y * s.y / (lw * lw));

	float a = radians(angle);
	vec2 dir = vec2(cos(a), sin(a));
	int n = int(clamp(segments, 1.0, 16.0) + 0.5);
	float sw = max(segWidth, 1e-4);
	for (int i = 0; i < 16; ++i)
	{
		if (i >= n)
			break;
		float h = float(i) * 4.0 + seed * 101.0;
		float k = mix(kMin, kMax, flareHash(h + 1.0));
		float cx = dot(flareMirror(f, k) - f.pos, dir);
		float sl = max(segLength * (0.5 + flareHash(h + 2.0)), 1e-4);
		float u = (s.x - cx) / sl;
		float v = (s.y - stack * (2.0 * flareHash(h + 3.0) - 1.0)) / sw;
		float shape = exp(-u * u * u * u - v * v);   // flat-topped dash
		vec3 tip = mix(tip_color, flareSpectrum(0.5 + 0.5 * clamp(u, -1.0, 1.0)), clamp(tipSpectrum, 0.0, 1.0));
		vec3 c = mix(seg_color, tip, smoothstep(0.2, 1.0, abs(u))) * shape;
		if (segTex > 0.0)
		{
			// the Caustic / Light_Pair shapes span about 0.63 of the image each side
			vec2 q = vec2(u * sl * sign(flareHash(h + 5.0) - 0.5), v * sw) / (1.6 * sl);
			c = mix(c, seg_color * flareSprite(segSampler, q), clamp(segTex, 0.0, 1.0));
		}
		light += segAmount * c * (0.5 + 0.5 * flareHash(h + 4.0)) * exp(-abs(cx) / len);
	}

	if (coreGapAmount > 0.0)
		light *= 1.0 - clamp(coreGapAmount, 0.0, 1.0) * (1.0 - smoothstep(0.3 * coreGap, coreGap, abs(s.x)));

	FragColor = vec4(flareScreen(src.rgb, light * f.color * f.vis * env), src.a);
}
