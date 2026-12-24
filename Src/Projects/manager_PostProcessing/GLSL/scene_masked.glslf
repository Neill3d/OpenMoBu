//
// Fragment shader - Render 3d Model for masking
//
//	Post Processing Toolkit
//
// Sergei <Neill3d> Solokhin 2018-2026
//
// GitHub page - https://github.com/Neill3d/OpenMoBu
// Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE
//
//	Special for Les Androids Associes
//
// output: .r - mask coverage, .g - a value per model (the first material Emissive Factor / 4, clamped to 0..1)
//

#version 430 compatibility


/////////////////////////////////////////////////////
// Rim effect, could be used as a falloff for the mask appearance

uniform vec4		baseColor;
uniform vec4		rimOptions;
uniform vec4		rimColor;

uniform float		maskValue;		// a value of the model for the .g channel

uniform vec4		depthOptions;	// x - use depth test, y - depth bias in scene units
uniform sampler2D	sceneDepthSampler;

layout(location = 4) uniform mat4 projMatrix;

float ApplyRim(in vec3 Nn, in vec3 inPw, in vec4 rimOptions, in vec4 rimColor, inout vec4 difColor)
{
	float f = 0.0;
	if( rimOptions.x > 0. ) {
		f = rimOptions.y * abs( dot( Nn, normalize(inPw) ) );
		f = rimOptions.x * ( 1. - smoothstep( 0.0, 1., f ) );

		difColor.rgb = mix(difColor.rgb, rimColor.rgb, f);
	}
	return f;
}

// a positive distance from the camera along the view direction
float ViewDepthFromWindowDepth(in float windowDepth)
{
	float ndcZ = windowDepth * 2.0 - 1.0;
	if (projMatrix[3][3] < 0.5)
	{
		// perspective projection
		return projMatrix[3][2] / (ndcZ + projMatrix[2][2]);
	}
	// orthographic projection
	return (projMatrix[3][2] - ndcZ) / projMatrix[2][2];
}

//////////////////////////////////////////////////////////////////
// input and output attributes

	layout(location=0) smooth in vec3 inNw;
	layout(location=2) smooth in vec3 inPw;

	layout(location=0) out vec4 	outColor;

void main (void)
{
	if (depthOptions.x > 0.0)
	{
		// the scene depth buffer has the same size as the mask
		vec2 uv = gl_FragCoord.xy / vec2(textureSize(sceneDepthSampler, 0));
		float sceneDepth = ViewDepthFromWindowDepth(texture(sceneDepthSampler, uv).r);
		float fragDepth = -inPw.z; // a view space position

		if (fragDepth > sceneDepth + depthOptions.y)
			discard;
	}

	vec3 Nn = normalize(inNw);
	vec4 color = baseColor;

	float rim = ApplyRim(Nn, inPw, rimOptions, rimColor, color);

	// the value follows the rim falloff of the coverage
	outColor = vec4(color.r, maskValue * (1.0 - rim), 0.0, 1.0);
}
