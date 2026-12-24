
#pragma once

// postprocessing_helper.h
/*
Sergei <Neill3d> Solokhin 2018

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE
*/

//--- SDK include
#include <fbsdk/fbsdk.h>
#include "nv_math.h"
#include <functional>

class FXMaskingShader;

//
enum EImageCompression
{
	eImageCompressionDefault,
	eImageCompressionS3TC,
	eImageCompressionETC2,	// for gles 3.0 compatible,
	eImageCompressionASTC
};

//Louis
//Modifiable Flares
enum EFlareType
{
	flare1,
	flare2,
	flare3,
};

// where the motion blur exposure is, relative to the current frame
enum EMotionBlurDirection
{
	eMotionBlurTrail,		//!< the shutter closes at the current frame, a trail behind the motion
	eMotionBlurBothWays		//!< the shutter is centred on the current frame, a blur both ways
};

// 
enum EMaskingChannel
{
	eMaskA,
	eMaskB,
	eMaskC,
	eMaskD
};

/////////////////////
/*
struct CompressImageHeader
{
	float			timestamp;
	float			aspect;			// original image aspect
	int				compressedSize;
	int				internalFormat;	// compressed format
	unsigned short	width;
	unsigned short	height;
};
*/
size_t RgEtc1_CompressSingleImage(unsigned char *stream, int imagewidth, int imageheight,
	unsigned char *imagedata, int pitch, int quality=0);

size_t CompressImageBegin(unsigned char *stream, int imagewidth, int imageheight,
	unsigned char *imagedata, int pitch, int quality);
size_t CompressImageEnd();

///////////////////

void ComputeCameraOrthoPoints(const float renderWidth, const float renderHeight, FBModel *pCamera, double farPlane, double nearPlane, nv::vec3 *points);
void ComputeCameraFrustumPoints(const float renderWidth, const float renderHeight, FBModel *pCamera, double farPlane, double nearPlane, double FieldOfView, nv::vec3 *points);

void RenderMaskedModels(const int maskIndex, FBCamera* camera, std::function<void(FBModel*, FXMaskingShader*)> preDrawCallback);