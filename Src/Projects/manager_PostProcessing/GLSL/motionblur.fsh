
//
// Fragment Shader - Motion Blur
//
//	Post Processing Toolkit
//
//	Sergei <Neill3d> Solokhin 2018-2026
//
//	GitHub page - https://github.com/Neill3d/OpenMoBu
//	Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE
//
//	Special for Les Androids Associes
//

#version 140

in vec2 texCoord;
out vec4 FragColor;

uniform	sampler2D	inputSampler;
uniform sampler2D	depthSampler;
uniform sampler2D	maskSampler;

uniform float		useMasking;

// a part of the camera motion between two frames that is blurred, 1.0 is the whole motion (360 degrees shutter)
uniform float		amount;
// the exposure is [shutterOffset; shutterOffset + 1] frames back from the current one:
//  0.0 - the shutter closes at the current frame (a trail behind the motion),
//  -0.5 - the shutter is centred on the current frame (a blur both ways)
uniform float		shutterOffset;

uniform float	upperClip;
uniform float	lowerClip;

uniform vec2	texelSize;
uniform float	zNear;
uniform float	zFar;

uniform mat4 invModelViewProj;	// clip space -> world space of the current frame
uniform mat4 prevFrameModelViewProj; 	// world space -> clip space of the camera one animation frame back

// a blur longer than that (in texture coordinates) is a jump rather than a motion
const float MAX_BLUR_LENGTH = 0.1;

// samples of the neighbourhood to find the fastest motion around (a trail can come from a neighbour)
const int NEIGHBOUR_SAMPLES = 8;
// samples along a motion
const int MOTION_SAMPLES = 8;
// time slots of the exposure, the nearest surface wins in a slot
const int TIME_SLOTS = 8;

// a relative depth difference of the same surface
const float SAME_SURFACE_DEPTH = 0.03;

// -----------------------------------------------------------------------

float LinearDepth(float d)
{
	return zNear * zFar / max(zFar - d * (zFar - zNear), 1e-6);
}

// a screen motion of a static scene point at uv during one frame (in texture coordinates, scaled by amount),
//  depth is the linear depth of the point
vec2 PointMotion(vec2 uv, out float depth)
{
	float d = texture(depthSampler, uv).x;
	depth = LinearDepth(d);

	vec4 currentPos = vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
	vec4 worldPos = invModelViewProj * currentPos;
	worldPos /= worldPos.w;

	// where the same world position was on the screen one frame back
	vec4 previousPos = prevFrameModelViewProj * worldPos;
	if (previousPos.w <= 0.0)
		return vec2(0.0);

	previousPos /= previousPos.w;
	// [-1; 1] clip space is twice as large as texture coordinates
	vec2 motion = (currentPos.xy - previousPos.xy) * 0.5 * amount;

	float len = length(motion);
	if (len > MAX_BLUR_LENGTH)
		motion *= MAX_BLUR_LENGTH / len;
	return motion;
}

vec4 slotColor[TIME_SLOTS];
float slotDepth[TIME_SLOTS];
bool slotIsOwn[TIME_SLOTS];

// a point at samplePos with its own motion covers the pixel at some moment of the exposure?
//  a point now at samplePos was at samplePos - motion * t, t is the time back in frames
void TrySample(vec2 uv, float pixelDepth, vec2 samplePos)
{
	float sampleDepth;
	vec2 motion = PointMotion(samplePos, sampleDepth);
	float motionLen2 = dot(motion, motion);
	if (motionLen2 < 1e-10)
		return;

	vec2 delta = samplePos - uv;
	float t = dot(delta, motion) / motionLen2;
	// t is measured in frames back from the current one
	float exposure = t - shutterOffset; // 0..1 inside the exposure
	if (exposure < 0.0 || exposure > 1.0)
		return;

	// the path of the point has to pass through the pixel, not just near it
	float tolerance = 1.5 * max(texelSize.x, texelSize.y) + 0.1 * sqrt(motionLen2);
	if (length(delta - motion * t) > tolerance)
		return;

	// a surface behind the pixel's own surface is hidden by it
	bool isSame = abs(sampleDepth - pixelDepth) <= SAME_SURFACE_DEPTH * pixelDepth;
	bool isFront = sampleDepth < pixelDepth && !isSame;
	if (!isSame && !isFront)
		return;

	int slot = clamp(int(exposure * float(TIME_SLOTS)), 0, TIME_SLOTS - 1);
	// the nearest surface wins in a time slot, the own colour is only a default
	if (slotIsOwn[slot] || sampleDepth < slotDepth[slot] * (1.0 - SAME_SURFACE_DEPTH))
	{
		slotColor[slot] = texture(inputSampler, samplePos);
		slotDepth[slot] = sampleDepth;
		slotIsOwn[slot] = false;
	}
}

void main()
{
	vec2 uv = texCoord;
	vec4 inputColor = texture(inputSampler, uv);

	if (uv.y < upperClip || uv.y > lowerClip)
	{
		FragColor = inputColor;
		return;
	}

	float pixelDepth;
	vec2 pixelMotion = PointMotion(uv, pixelDepth);

	// the fastest motion around, a trail of a neighbour object could cover the pixel
	vec2 maxMotion = pixelMotion;
	for (int i = 0; i < NEIGHBOUR_SAMPLES; ++i)
	{
		float angle = 6.2831853 * (float(i) + 0.5) / float(NEIGHBOUR_SAMPLES);
		float radius = MAX_BLUR_LENGTH * ((i % 2 == 0) ? 0.35 : 0.8);
		float neighbourDepth;
		vec2 neighbourMotion = PointMotion(uv + vec2(cos(angle), sin(angle)) * radius, neighbourDepth);
		if (dot(neighbourMotion, neighbourMotion) > dot(maxMotion, maxMotion))
			maxMotion = neighbourMotion;
	}

	if (length(maxMotion) < 0.5 * min(texelSize.x, texelSize.y))
	{
		FragColor = inputColor;
		return;
	}

	for (int i = 0; i < TIME_SLOTS; ++i)
	{
		slotColor[i] = inputColor;
		slotDepth[i] = pixelDepth;
		slotIsOwn[i] = true;
	}

	// a point now at Y covered the pixel t frames back when uv = Y - motion * t

	// points of the own surface, along its own motion
	for (int i = 0; i < MOTION_SAMPLES; ++i)
	{
		float t = shutterOffset + (float(i) + 0.5) / float(MOTION_SAMPLES);
		TrySample(uv, pixelDepth, uv + pixelMotion * t);
	}

	// points of other surfaces, along the fastest motion around, both directions
	//  (a neighbour can move in the opposite direction, an orbit around a pivot)
	for (int i = 0; i < MOTION_SAMPLES; ++i)
	{
		float s = ((float(i) + 0.5) / float(MOTION_SAMPLES)) * 2.0 - 1.0;
		TrySample(uv, pixelDepth, uv + maxMotion * s);
	}

	vec4 outcolor = vec4(0.0);
	for (int i = 0; i < TIME_SLOTS; ++i)
	{
		outcolor += slotColor[i];
	}
	outcolor /= float(TIME_SLOTS);

	//
	// masking

	if (useMasking > 0.0)
	{
		float mask = texture(maskSampler, uv).r;
		outcolor.rgb = mix(outcolor.rgb, inputColor.rgb, mask * useMasking);
	}

	FragColor = outcolor;
}
