#pragma once
#include <GLES3/gl3.h>
#include <cstdint>
#include <algorithm>

// One configuration per surface size and requested tier. Cache degraded results too.
struct SceneTargets {
    int width = 0, height = 0, tier = -1, samples = 1;
    bool hdr = false;
    GLuint scene = 0, color = 0, depth = 0, multi = 0, multiColor = 0;
    GLuint bloom[2]{}, glow[2]{};
    GLuint shadow = 0, shadowDepth = 0;
    static constexpr int shadowSize = 1024;
    int bloomWidth() const { return std::max(1, width / 4); }
    int bloomHeight() const { return std::max(1, height / 4); }

    void releaseBloom() {
        glDeleteFramebuffers(2, bloom);
        glDeleteTextures(2, glow);
        bloom[0] = bloom[1] = glow[0] = glow[1] = 0;
    }
    void releaseScene() {
        glDeleteFramebuffers(1, &scene);
        glDeleteTextures(1, &color);
        glDeleteFramebuffers(1, &multi);
        glDeleteRenderbuffers(1, &multiColor);
        glDeleteRenderbuffers(1, &depth);
        scene = color = multi = multiColor = depth = 0;
        hdr = false;
        samples = 1;
    }
    void releaseShadow() {
        glDeleteFramebuffers(1, &shadow);
        glDeleteTextures(1, &shadowDepth);
        shadow = shadowDepth = 0;
    }
    static bool complete() {
        GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        bool ok = status == GL_FRAMEBUFFER_COMPLETE;
        while (glGetError() != GL_NO_ERROR) ok = false;
        return ok;
    }
    static void textureTarget(GLuint& fbo, GLuint& tex, GLenum format, int w, int h) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, format, w, h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        bool depthOnly = format == GL_DEPTH_COMPONENT16;
        glFramebufferTexture2D(GL_FRAMEBUFFER, depthOnly ? GL_DEPTH_ATTACHMENT : GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, tex, 0);
        if (depthOnly) {
            const GLenum none = GL_NONE;
            glDrawBuffers(1, &none);
            glReadBuffer(GL_NONE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        }
    }
    static bool supports(GLenum format, int count) {
        if (count == 1) return true;
        GLint values[16]{};
        glGetInternalformativ(GL_RENDERBUFFER, format, GL_SAMPLES, 16, values);
        for (int v : values) if (v == count) return true;
        return false;
    }
    void attach(GLuint& rb, GLenum attachment, GLenum format, int count) {
        glGenRenderbuffers(1, &rb);
        glBindRenderbuffer(GL_RENDERBUFFER, rb);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, count == 1 ? 0 : count, format, width, height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, attachment, GL_RENDERBUFFER, rb);
    }
    bool allocateScene(GLenum format, int maxSamples) {
        for (int n = maxSamples; n >= 1; n /= 2) {
            if (!supports(format, n)) continue;
            for (GLenum z : {GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT16}) {
                if (!supports(z, n)) continue;
                textureTarget(scene, color, format, width, height);
                if (!complete()) { releaseScene(); return false; }
                if (n > 1) {
                    glGenFramebuffers(1, &multi);
                    glBindFramebuffer(GL_FRAMEBUFFER, multi);
                    attach(multiColor, GL_COLOR_ATTACHMENT0, format, n);
                }
                attach(depth, GL_DEPTH_ATTACHMENT, z, n);
                if (complete()) {
                    samples = n;
                    hdr = format == GL_RGBA16F;
                    return true;
                }
                releaseScene();
            }
        }
        return false;
    }
    void configure(int w, int h, int mode, bool allowHdr, bool allowBloom, bool allowShadow) {
        if (width == w && height == h && tier == mode) return;
        releaseScene();
        releaseBloom();
        releaseShadow();
        width = w; height = h; tier = mode;
        if (mode <= 0 || w <= 0 || h <= 0) return;
        glActiveTexture(GL_TEXTURE0);
        // Bound multisample storage on QHD and larger screens.
        int64_t pixels = int64_t(w) * h;
        int cap = pixels > 3000000 ? 1 : (mode == 2 && pixels <= 2304000 ? 4 : 2);
        if (mode == 2 && allowHdr) allocateScene(GL_RGBA16F, cap);
        if (!scene) allocateScene(GL_RGBA8, cap);
        if (hdr && allowBloom) {
            for (int i = 0; i < 2; ++i) {
                textureTarget(bloom[i], glow[i], GL_RGBA16F, bloomWidth(), bloomHeight());
                if (!complete()) { releaseBloom(); break; }
            }
        }
        if (mode == 2 && scene && allowShadow) {
            textureTarget(shadow, shadowDepth, GL_DEPTH_COMPONENT16, shadowSize, shadowSize);
            if (!complete()) releaseShadow();
        }
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
};
