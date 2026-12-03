// Copyright 2013 The Flutter Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "flutter/shell/platform/linux_embedded/flutter_elinux_texture_registrar.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <mutex>

#include "flutter/shell/platform/embedder/embedder_struct_macros.h"
#include "flutter/shell/platform/linux_embedded/external_texture_egl_image.h"
#include "flutter/shell/platform/linux_embedded/external_texture_pixelbuffer.h"
#include "flutter/shell/platform/linux_embedded/flutter_elinux_engine.h"
#include "flutter/shell/platform/linux_embedded/flutter_elinux_view.h"

namespace {
static constexpr int64_t kInvalidTexture = -1;
}

namespace flutter {

FlutterELinuxTextureRegistrar::FlutterELinuxTextureRegistrar(
    FlutterELinuxEngine* engine,
    const GlProcs& gl_procs)
    : engine_(engine), gl_procs_(gl_procs) {}

int64_t FlutterELinuxTextureRegistrar::RegisterTexture(
    const FlutterDesktopTextureInfo* texture_info) {
  if (!gl_procs_.valid) {
    return kInvalidTexture;
  }

  if (texture_info->type == kFlutterDesktopPixelBufferTexture) {
    if (!texture_info->pixel_buffer_config.callback) {
      std::cerr << "Invalid pixel buffer texture callback." << std::endl;
      return kInvalidTexture;
    }

    return EmplaceTexture(std::make_unique<flutter::ExternalTexturePixelBuffer>(
        texture_info->pixel_buffer_config.callback,
        texture_info->pixel_buffer_config.user_data, gl_procs_));
  } else if (texture_info->type == kFlutterDesktopEGLImageTexture) {
    if (!texture_info->egl_image_config.callback) {
      std::cerr << "Invalid EGLImage texture callback." << std::endl;
      return kInvalidTexture;
    }

    return EmplaceTexture(std::make_unique<flutter::ExternalTextureEGLImage>(
        texture_info->egl_image_config.callback,
        texture_info->egl_image_config.user_data, gl_procs_));
  } else if (texture_info->type == kFlutterDesktopGpuSurfaceTexture) {
    std::cerr << "GpuSurfaceTexture is not yet supported." << std::endl;
    return kInvalidTexture;
  }

  std::cerr << "Attempted to register texture of unsupport type." << std::endl;
  return kInvalidTexture;
}

int64_t FlutterELinuxTextureRegistrar::EmplaceTexture(
    std::unique_ptr<ExternalTexture> texture) {
  int64_t texture_id = texture->texture_id();
  {
    std::lock_guard<std::mutex> lock(map_mutex_);
    textures_[texture_id] = std::move(texture);
  }

  engine_->task_runner()->RunNowOrPostTask([engine = engine_, texture_id]() {
    engine->RegisterExternalTexture(texture_id);
  });

  return texture_id;
}

void FlutterELinuxTextureRegistrar::UnregisterTexture(int64_t texture_id,
                                                      fml::closure callback) {
  engine_->task_runner()->RunNowOrPostTask([engine = engine_, texture_id]() {
    engine->UnregisterExternalTexture(texture_id);
  });

  bool posted = engine_->PostRasterThreadTask([this, texture_id, callback]() {
    {
      std::lock_guard<std::mutex> lock(map_mutex_);
      auto it = textures_.find(texture_id);
      if (it != textures_.end()) {
        textures_.erase(it);
      }
    }
    if (callback) {
      callback();
    }
  });

  if (!posted && callback) {
    callback();
  }
}

bool FlutterELinuxTextureRegistrar::MarkTextureFrameAvailable(
    int64_t texture_id) {
  {
    std::lock_guard<std::mutex> lock(map_mutex_);
    if (textures_.find(texture_id) == textures_.end()) {
      return false;
    }
  }
  engine_->task_runner()->RunNowOrPostTask([engine = engine_, texture_id]() {
    engine->MarkExternalTextureFrameAvailable(texture_id);
  });
  return true;
}

bool FlutterELinuxTextureRegistrar::MarkTextureFrameAvailableWithDamage(
    int64_t texture_id,
    size_t num_rects,
    const FlutterDesktopRect* damage_rects) {
  if (num_rects > 0 && damage_rects == nullptr) {
    return false;
  }

  {
    std::lock_guard<std::mutex> lock(map_mutex_);
    if (textures_.find(texture_id) == textures_.end()) {
      return false;
    }
  }

  if (num_rects > 0) {
    FlutterRect union_rect = {
        damage_rects[0].left,
        damage_rects[0].top,
        damage_rects[0].right,
        damage_rects[0].bottom,
    };
    if (!std::isfinite(union_rect.left) ||
        !std::isfinite(union_rect.top) ||
        !std::isfinite(union_rect.right) ||
        !std::isfinite(union_rect.bottom) ||
        union_rect.right <= union_rect.left ||
        union_rect.bottom <= union_rect.top) {
      return false;
    }
    for (size_t i = 1; i < num_rects; ++i) {
      const FlutterDesktopRect& rect = damage_rects[i];
      if (!std::isfinite(rect.left) || !std::isfinite(rect.top) ||
          !std::isfinite(rect.right) || !std::isfinite(rect.bottom) ||
          rect.right <= rect.left || rect.bottom <= rect.top) {
        return false;
      }
      union_rect.left = std::min(union_rect.left, damage_rects[i].left);
      union_rect.top = std::min(union_rect.top, damage_rects[i].top);
      union_rect.right = std::max(union_rect.right, damage_rects[i].right);
      union_rect.bottom = std::max(union_rect.bottom, damage_rects[i].bottom);
    }
    {
      std::lock_guard<std::mutex> lock(damage_mutex_);
      if (has_pending_damage_) {
        pending_damage_.left = std::min(pending_damage_.left, union_rect.left);
        pending_damage_.top = std::min(pending_damage_.top, union_rect.top);
        pending_damage_.right = std::max(pending_damage_.right, union_rect.right);
        pending_damage_.bottom = std::max(pending_damage_.bottom, union_rect.bottom);
      } else {
        pending_damage_ = union_rect;
        has_pending_damage_ = true;
      }
    }
  }
  engine_->task_runner()->RunNowOrPostTask([engine = engine_, texture_id]() {
    engine->MarkExternalTextureFrameAvailable(texture_id);
  });
  return true;
}

bool FlutterELinuxTextureRegistrar::GetAndClearPendingDamage(
    FlutterRect* out_damage) {
  std::lock_guard<std::mutex> lock(damage_mutex_);
  if (!has_pending_damage_) {
    return false;
  }
  if (out_damage) {
    *out_damage = pending_damage_;
  }
  has_pending_damage_ = false;
  return true;
}

bool FlutterELinuxTextureRegistrar::PopulateTexture(
    int64_t texture_id,
    size_t width,
    size_t height,
    FlutterOpenGLTexture* opengl_texture) {
  flutter::ExternalTexture* texture;
  {
    std::lock_guard<std::mutex> lock(map_mutex_);
    auto it = textures_.find(texture_id);
    if (it == textures_.end()) {
      return false;
    }
    texture = it->second.get();
  }
  return texture->PopulateTexture(width, height, opengl_texture);
}

void FlutterELinuxTextureRegistrar::ResolveGlFunctions(GlProcs& procs) {
  procs.glGenTextures =
      reinterpret_cast<glGenTexturesProc>(eglGetProcAddress("glGenTextures"));
  procs.glDeleteTextures = reinterpret_cast<glDeleteTexturesProc>(
      eglGetProcAddress("glDeleteTextures"));
  procs.glBindTexture =
      reinterpret_cast<glBindTextureProc>(eglGetProcAddress("glBindTexture"));
  procs.glTexParameteri = reinterpret_cast<glTexParameteriProc>(
      eglGetProcAddress("glTexParameteri"));
  procs.glTexImage2D =
      reinterpret_cast<glTexImage2DProc>(eglGetProcAddress("glTexImage2D"));
  procs.glEGLImageTargetTexture2DOES =
      reinterpret_cast<glEGLImageTargetTexture2DOESProc>(
          eglGetProcAddress("glEGLImageTargetTexture2DOES"));
  procs.valid = procs.glGenTextures && procs.glDeleteTextures &&
                procs.glBindTexture && procs.glTexParameteri &&
                procs.glTexImage2D && procs.glEGLImageTargetTexture2DOES;
}

};  // namespace flutter
