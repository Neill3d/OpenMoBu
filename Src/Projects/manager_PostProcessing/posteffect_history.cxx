/**	\file	posteffect_history.cxx

Sergei <Neill3d> Solokhin 2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

#include "posteffect_history.h"

#include <algorithm>

void SetFramebufferColorFormat(FrameBuffer* buffer, int numberOfColorAttachments, EEffectBufferFormat format)
{
	if (!buffer)
		return;

	const bool isFloat = (format == EEffectBufferFormat::RGBA16F);
	for (int i = 0; i < numberOfColorAttachments; ++i)
	{
		buffer->SetColorFormat(i, GL_RGBA);
		buffer->SetColorInternalFormat(i, isFloat ? GL_RGBA16F : GL_RGBA8);
		buffer->SetColorType(i, isFloat ? GL_HALF_FLOAT : GL_UNSIGNED_BYTE);
	}
}

const char* GetBufferFormatNameSuffix(EEffectBufferFormat format) noexcept
{
	return (format == EEffectBufferFormat::RGBA16F) ? "_rgba16f" : "";
}

EffectHistory::EffectHistory(int width, int height, EEffectBufferFormat format)
	: mWidth(std::max(1, width))
	, mHeight(std::max(1, height))
	, mFormat(format)
{
	constexpr int flags = FrameBuffer::eCreateColorTexture | FrameBuffer::eDeleteFramebufferOnCleanup;
	constexpr int numberOfColorAttachments = 2;
	mFramebuffer = std::make_unique<FrameBuffer>(mWidth, mHeight, flags, numberOfColorAttachments);

	SetFramebufferColorFormat(mFramebuffer.get(), numberOfColorAttachments, format);

	for (int i = 0; i < numberOfColorAttachments; ++i)
	{
		// NOTE: a reprojected history is read between texels
		mFramebuffer->SetFilter(i, FrameBuffer::filterLinear);
		mFramebuffer->SetClamp(i, GL_CLAMP_TO_EDGE);
	}

	// NOTE: textures are created on resize
	mFramebuffer->ReSize(mWidth, mHeight);
	Clear();
}

bool EffectHistory::IsOk() const
{
	return mFramebuffer && mFramebuffer->GetFrameBuffer() != 0
		&& mFramebuffer->GetColorObject(0) != 0 && mFramebuffer->GetColorObject(1) != 0;
}

bool EffectHistory::IsCompatible(int width, int height, EEffectBufferFormat format) const noexcept
{
	return mWidth == std::max(1, width) && mHeight == std::max(1, height) && mFormat == format;
}

GLuint EffectHistory::GetPreviousTexture(uint64_t frameIndex) const
{
	const int attachment = IsWrittenInFrame(frameIndex) ? GetWriteAttachment() : mReadAttachment;
	return (mFramebuffer) ? mFramebuffer->GetColorObject(attachment) : 0;
}

const EffectHistoryRecord& EffectHistory::GetPreviousRecord(uint64_t frameIndex) const
{
	const int attachment = IsWrittenInFrame(frameIndex) ? GetWriteAttachment() : mReadAttachment;
	return mRecords[attachment];
}

void EffectHistory::CommitWrite(uint64_t frameIndex, const EffectHistoryRecord& record)
{
	const int writeAttachment = GetWriteAttachment();
	mRecords[writeAttachment] = record;
	mRecords[writeAttachment].hasContent = true;

	mReadAttachment = writeAttachment;
	mLastWriteFrame = frameIndex;
}

void EffectHistory::Clear()
{
	if (!IsOk())
		return;

	GLint currentFBO = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &currentFBO);
	GLfloat clearColor[4]{ 0.0f, 0.0f, 0.0f, 0.0f };
	glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor);

	glBindFramebuffer(GL_FRAMEBUFFER, mFramebuffer->GetFrameBuffer());
	glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
	for (int i = 0; i < 2; ++i)
	{
		glDrawBuffer(GL_COLOR_ATTACHMENT0 + i);
		glClear(GL_COLOR_BUFFER_BIT);
	}
	glDrawBuffer(GL_COLOR_ATTACHMENT0);

	glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
	glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(currentFBO));
}
