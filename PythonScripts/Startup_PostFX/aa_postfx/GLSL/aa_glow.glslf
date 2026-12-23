#version 140
// AA Glow: adds the glow passes to the frame. glowSampler = AA_GlowSource (narrow core),
// glowWideSampler / glowWiderSampler = the two wide passes (aa_glow_blur.glslf): the long tail.
// Each mesh's own Emissive Factor is already in the source pass (mask .g); emissive here is only
// an overall multiplier, 1 by default.

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;
uniform sampler2D glowSampler;
uniform sampler2D glowWideSampler;
uniform sampler2D glowWiderSampler;

uniform float intensity_slider;  // master, 100 = glow added at full strength
uniform float softness_slider;   // 0 = core only (follows the shape), 100 = mostly the long tail
uniform float emissive;
uniform vec3 tint_color;

void main()
{
	vec4 c = texture(inputSampler, texCoord);
	float soft = 0.01 * softness_slider;
	vec3 glow = texture(glowSampler, texCoord).rgb * (1.0 - 0.6 * soft)
	          + texture(glowWideSampler, texCoord).rgb * (1.5 * soft)
	          + texture(glowWiderSampler, texCoord).rgb * (2.0 * soft);
	FragColor = vec4(c.rgb + glow * tint_color * (0.01 * intensity_slider) * max(emissive, 0.0), c.a);
}
