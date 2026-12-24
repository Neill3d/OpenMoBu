#version 140

// a variation "posterize" of tone.glslf

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;

uniform float strength_slider;	// 0..100, shared with other variations, 0 is the default 100
uniform int levels;				// number of color levels, 0 is the default 4

// 0 is the default full strength, so the effect is visible on a new effect object
float Strength()
{
	return (strength_slider > 0.0) ? 0.01 * strength_slider : 1.0;
}

void main(void)
{
	vec4 color = texture(inputSampler, texCoord);

	float count = float((levels > 1) ? levels : 4);
	vec3 toned = floor(color.rgb * count + 0.5) / count;

	FragColor = vec4(mix(color.rgb, toned, Strength()), color.a);
}
