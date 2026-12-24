#version 140

// a sample of user effect variations
//  tone.glslf is the variation 0, tone_sepia.glslf and tone_posterize.glslf are found next to it
//  when "Use Variations" is on. The "strength" property is shared by all variations.
//  this variation: a warm / cold color balance

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;

uniform float strength_slider;	// 0..100, how much of the effect is applied, 0 is the default 100
uniform float warmth_slider;	// 0..100, 50 is neutral

// 0 is the default full strength, so the effect is visible on a new effect object
float Strength()
{
	return (strength_slider > 0.0) ? 0.01 * strength_slider : 1.0;
}

void main(void)
{
	vec4 color = texture(inputSampler, texCoord);

	float warmth = 0.01 * warmth_slider - 0.5;
	vec3 toned = color.rgb + vec3(warmth, 0.0, -warmth) * 0.3;

	FragColor = vec4(mix(color.rgb, clamp(toned, 0.0, 1.0), Strength()), color.a);
}
