#version 140
// AA Lens Dirt: dirt texture lit by
//   * a base level, so the whole lens always looks a bit dirty,
//   * the bright parts of the frame (glowSampler, from aa_lens_glow.glslf),
//   * scene lights, each laid out like a lens flare: a glow around the light, a band along the
//     axis light -> frame centre, and ghosts on the opposite side. A light may be off frame.
// A fixed low-frequency noise breaks the brightness up so it never looks like a clean gradient.
// The lights come from the effect's "dirtLight" list slot (Post Processing plugin, OpenMoBu 2027.0 or
// later): drop any number of scene lights on it. The plugin runs one pass per light, each reading
// the previous one, so every pass adds its light's dirt and only pass 0 adds the base level and
// the glow (with no light there is still that one pass). Scenes saved with the old single slot
// keep their light.

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;
uniform sampler2D glowSampler;    // connect the Lens Glow effect
uniform sampler2D dirtSampler;    // connect the dirt texture
uniform vec2 iResolution;

uniform float intensity_slider;   // master level of the whole effect
uniform vec3 tint_color;
uniform float dirtBlack;          // dirt map black level: raise it for maps with a baked glow
uniform float baseLevel;          // dirt visible everywhere, lit by nothing in particular
uniform float glowAmount;         // dirt lit by on-screen highlights
uniform float lightRadius;        // glow around the light, in frame heights
uniform float streakAmount;       // band + ghosts along the flare axis
uniform float variation;          // 0 = smooth, 1 = strongly broken up
uniform float seed;               // changes the variation pattern

uniform int iPass;                // system uniform: index of the light of this pass

// list slot "dirtLight", filled by the plugin with the light of the current pass
uniform vec3 dirtLight_objects_screen;      // (u, v, view depth); depth < 0 behind the camera
uniform vec3 dirtLight_objects_color;
uniform float dirtLight_objects_intensity;  // light Intensity / 100
uniform float dirtLight_objects_connected;

float hash(vec2 p)
{
	return fract(sin(dot(p, vec2(127.1, 311.7)) + seed * 17.13) * 43758.5453);
}

float valueNoise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x),
	           mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

float gauss(vec2 d, float r)
{
	return exp(-dot(d, d) / (r * r));
}

vec3 lightOnLens(vec2 aspect)
{
	if (dirtLight_objects_connected < 0.5 || dirtLight_objects_intensity <= 0.0
		|| dirtLight_objects_screen.z <= 0.0)       // nothing connected, light off, or behind the camera
		return vec3(0.0);

	vec2 lightUV = dirtLight_objects_screen.xy;
	vec2 p = texCoord * aspect;
	vec2 l = lightUV * aspect;
	vec2 c = vec2(0.5) * aspect;
	float r = max(lightRadius, 1e-3);

	float lit = gauss(p - l, r);

	// flare axis: light -> centre -> opposite side
	vec2 axis = c - l;
	float len = max(length(axis), 1e-3);
	vec2 dir = axis / len;
	float t = dot(p - l, dir) / len;                  // 0 at the light, 1 at the centre
	float across = dot(p - l, vec2(-dir.y, dir.x));
	float band = exp(-across * across / (0.25 * r * r)) * exp(-0.5 * t * t);
	float ghosts = gauss(p - (l + axis * 1.6), 0.6 * r) + 0.6 * gauss(p - (l + axis * 2.3), 0.9 * r);
	lit += streakAmount * (0.5 * band + ghosts);

	return dirtLight_objects_color * dirtLight_objects_intensity * lit;
}

void main()
{
	vec4 src = texture(inputSampler, texCoord);
	vec3 dirt = max(texture(dirtSampler, texCoord).rgb - dirtBlack, 0.0) / max(1.0 - dirtBlack, 1e-3);
	vec2 aspect = vec2(iResolution.x / iResolution.y, 1.0);

	vec3 lit = lightOnLens(aspect);
	if (iPass == 0)
		lit += vec3(baseLevel) + texture(glowSampler, texCoord).rgb * glowAmount;

	vec2 q = texCoord * aspect;
	float n = 0.65 * valueNoise(q * 2.5) + 0.35 * valueNoise(q * 6.0);
	lit *= mix(1.0, 0.2 + 1.6 * n, clamp(variation, 0.0, 1.0));

	FragColor = vec4(src.rgb + dirt * lit * tint_color * (0.01 * intensity_slider), src.a);
}
