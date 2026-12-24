#version 140

// a variation "invert" of tone.glslf
//  it has only the shared "strength" uniform, so other variation properties are hidden

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;

uniform float strength_slider;	// 0..100, shared with other variations, 0 is the default 100

// 0 is the default full strength, so the effect is visible on a new effect object
float Strength()
{
	return (strength_slider > 0.0) ? 0.01 * strength_slider : 1.0;
}

void main(void)
{
	vec4 color = texture(inputSampler, texCoord);
	FragColor = vec4(mix(color.rgb, vec3(1.0) - color.rgb, Strength()), color.a);
}
