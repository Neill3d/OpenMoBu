#version 140
// AA Lens Glow: bright pass + very wide blur of the frame.
// Meant to run at Resolution "Downscale 1/4" and feed aa_lens_dirt.glslf (glowSampler).

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;
uniform vec2 iResolution;

uniform float threshold;      // luminance kept above this (0..1+)
uniform float spread_slider;  // blur radius, % of frame height

const int TAPS = 64;
const float GOLDEN_ANGLE = 2.39996323;

void main()
{
	float aspect = iResolution.x / iResolution.y;
	float radius = 0.01 * spread_slider;

	vec3 sum = vec3(0.0);
	float wsum = 0.0;
	for (int i = 0; i < TAPS; ++i)
	{
		// golden-angle spiral, evenly covers the disc
		float r = sqrt((float(i) + 0.5) / float(TAPS));
		float a = float(i) * GOLDEN_ANGLE;
		vec2 uv = texCoord + vec2(cos(a) / aspect, sin(a)) * r * radius;

		vec3 c = texture(inputSampler, clamp(uv, 0.0, 1.0)).rgb;
		float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
		float w = 1.0 - r * r;  // soft falloff towards the rim
		sum += c * (max(lum - threshold, 0.0) / max(lum, 1e-4)) * w;
		wsum += w;
	}
	FragColor = vec4(sum / wsum, 1.0);
}
