#version 140
// AA Bokeh DOF, pass 2 of 2 (full resolution, in the post chain): blends the sharp frame with
// the half-res bokeh pass (aa_bokeh_gather.glslf, connected to gatherSampler) by its alpha.

in vec2 texCoord;
out vec4 FragColor;

uniform sampler2D inputSampler;
uniform sampler2D gatherSampler;  // connect the bokeh pass
// The plugin only binds the depth texture when an effect IN THE CHAIN reads it; the bokeh pass
// is not in the chain, so this pass reads it to keep it bound.
uniform sampler2D depthSampler;

void main()
{
	vec4 src = texture(inputSampler, texCoord);
	vec4 bokeh = texture(gatherSampler, texCoord);
	float keepDepthBound = step(-1.0, texture(depthSampler, texCoord).x);   // always 1
	FragColor = vec4(mix(src.rgb, bokeh.rgb, bokeh.a * keepDepthBound), src.a);
}
