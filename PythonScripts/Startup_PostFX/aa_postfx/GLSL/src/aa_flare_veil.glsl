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
