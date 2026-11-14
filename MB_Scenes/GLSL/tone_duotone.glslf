#version 140

// a variation "duotone" of tone.glslf
//  it has four uniforms: the shared "strength" and three own ones

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;

uniform float strength_slider;	// 0..100, shared with other variations, 0 is the default 100
uniform vec3 shadow_color;		// a color of dark tones, black is the default dark blue
uniform vec3 highlight_color;	// a color of bright tones, black is the default warm yellow
uniform float balance_slider;	// 0..100, where shadows turn into highlights, 0 is the default 50

// 0 is the default full strength, so the effect is visible on a new effect object
float Strength()
{
	return (strength_slider > 0.0) ? 0.01 * strength_slider : 1.0;
}

void main(void)
{
	vec4 color = texture(inputSampler, texCoord);

	vec3 shadow = (dot(shadow_color, vec3(1.0)) > 0.0) ? shadow_color : vec3(0.1, 0.15, 0.4);
	vec3 highlight = (dot(highlight_color, vec3(1.0)) > 0.0) ? highlight_color : vec3(1.0, 0.9, 0.5);
	float balance = (balance_slider > 0.0) ? 0.01 * balance_slider : 0.5;

	float luminance = dot(color.rgb, vec3(0.299, 0.587, 0.114));
	float t = smoothstep(balance - 0.35, balance + 0.35, luminance);
	vec3 toned = mix(shadow, highlight, t);

	FragColor = vec4(mix(color.rgb, toned, Strength()), color.a);
}
