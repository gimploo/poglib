#pragma once
#include "./common.h"
#include "./framebuffer.h"


glframebuffer_t glframebuffer_hdr(const u32 screen_width, const u32 screen_height)
{
	u32 hdrfbo;
	glGenFramebuffers(1, &hdrfbo);

	u32 colorbuffer1_id;
	GL_CHECK(glGenTextures(1, &colorbuffer1_id));
	GL_CHECK(glBindTexture(GL_TEXTURE_2D, colorbuffer1_id));
	GL_CHECK(glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, screen_width, screen_height, 0, GL_RGBA, GL_FLOAT, NULL));
	GL_CHECK(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
	GL_CHECK(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));

	u32 colorbuffer2_id;
	GL_CHECK(glGenTextures(1, &colorbuffer2_id));
	GL_CHECK(glBindTexture(GL_TEXTURE_2D, colorbuffer2_id));
	GL_CHECK(glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, screen_width, screen_height, 0, GL_RGBA, GL_FLOAT, NULL));
	GL_CHECK(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
	GL_CHECK(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));


	u32 depthbuffer_id;
	GL_CHECK(glGenTextures(1, &depthbuffer_id));
	GL_CHECK(glBindTexture(GL_TEXTURE_2D, depthbuffer_id));
	GL_CHECK(glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT16, screen_width, screen_height, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL));
	GL_CHECK(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
	GL_CHECK(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));

	GL_CHECK(glBindFramebuffer(GL_FRAMEBUFFER, hdrfbo));
    GL_CHECK(glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorbuffer1_id, 0));
    GL_CHECK(glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, colorbuffer2_id, 0));
    GL_CHECK(glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthbuffer_id, 0));

	GL_CHECK(glDrawBuffers(2, (u32 [2]){ GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 }));

	ASSERT(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);

	GL_CHECK(glBindFramebuffer(GL_FRAMEBUFFER, 0));

    return (glframebuffer_t) {
        .fbo_id = hdrfbo,
		.colortextureids = {
			colorbuffer1_id,
			colorbuffer2_id,
		},
		.depthtextureid = depthbuffer_id
    };
}

