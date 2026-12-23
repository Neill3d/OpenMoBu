#version 140
// AA Glow, first pass: what glows, with a narrow blur. Runs at Resolution "Downscale 1/4"; feeds
// aa_glow.glslf (glowSampler) and the first wide pass aa_glow_blur.glslf.
//   meshMode off: the frame's highlights (luminance above threshold).
//   meshMode on : the pixels of the meshes drawn into the plugin's mask (Glow.py puts them in
//                 mask D; this effect has Use Masking on, channel D), whatever their brightness,
//                 so a mesh glows with its own colour, by its own Emissive Factor: the mask's .g
//                 holds each model's first material Emissive Factor / 4 (plugin beta_23).

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;
uniform sampler2D maskSampler;
uniform vec2 iResolution;

uniform float threshold;      // highlight mode: luminance kept above this (0..1+)
uniform float spread_slider;  // blur radius, % of frame height
uniform float meshMode_flag;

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
		vec2 uv = clamp(texCoord + vec2(cos(a) / aspect, sin(a)) * r * radius, 0.0, 1.0);

		vec3 c = texture(inputSampler, uv).rgb;
		float keep;
		if (meshMode_flag > 0.5)
		{
			vec2 m = texture(maskSampler, uv).rg;
			keep = m.r * m.g * 4.0;
		}
		else
		{
			float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
			keep = max(lum - threshold, 0.0) / max(lum, 1e-4);
		}
		float w = exp(-4.0 * r * r);  // gaussian-like: a peaked core, not a flat disc
		sum += c * keep * w;
		wsum += w;
	}
	FragColor = vec4(sum / wsum, 1.0);
}
