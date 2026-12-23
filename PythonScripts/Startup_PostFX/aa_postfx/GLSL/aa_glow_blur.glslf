#version 140
// AA Glow, wide pass: blurs another glow pass (srcSampler) much wider. Two of them in a row
// (AA_GlowWide samples AA_GlowSource, AA_GlowWider samples AA_GlowWide) build the long soft tail
// that hides the shape of what glows. Each input is already smooth at about a third of this
// radius, so 64 taps over the wide disc do not show copies of the source.
// Runs at Resolution "Downscale 1/4".

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D srcSampler;
uniform vec2 iResolution;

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
		float r = sqrt((float(i) + 0.5) / float(TAPS));
		float a = float(i) * GOLDEN_ANGLE;
		vec2 uv = clamp(texCoord + vec2(cos(a) / aspect, sin(a)) * r * radius, 0.0, 1.0);
		float w = exp(-4.0 * r * r);
		sum += texture(srcSampler, uv).rgb * w;
		wsum += w;
	}
	FragColor = vec4(sum / wsum, 1.0);
}
