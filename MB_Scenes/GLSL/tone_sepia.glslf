#version 140

// a variation "sepia" of tone.glslf

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;

uniform float strength_slider;	// 0..100, shared with other variations, 0 is the default 100
uniform vec3 tint_color;		// a sepia tint

// 0 is the default full strength, so the effect is visible on a new effect object
float Strength()
{
	return (strength_slider > 0.0) ? 0.01 * strength_slider : 1.0;
}

void main(void)
{
	vec4 color = texture(inputSampler, texCoord);

	float luminance = dot(color.rgb, vec3(0.299, 0.587, 0.114));
	vec3 tint = (dot(tint_color, vec3(1.0)) > 0.0) ? tint_color : vec3(1.0, 0.85, 0.6);
	vec3 toned = luminance * tint;

	FragColor = vec4(mix(color.rgb, toned, Strength()), color.a);
}
