// Copyright 2023 Sony Corporation. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "flutter/shell/platform/linux_embedded/surface/surface_gl.h"

namespace flutter {

SurfaceGl::SurfaceGl(std::unique_ptr<ContextEgl> context) {
  context_ = std::move(context);
}

bool SurfaceGl::GLContextMakeCurrent() const {
  return onscreen_surface_->MakeCurrent();
}

bool SurfaceGl::GLContextClearCurrent() const {
  return context_->ClearCurrent();
}

bool SurfaceGl::GLContextPresent(uint32_t fbo_id) const {
  NotifyWillSwap();
  if (!onscreen_surface_->SwapBuffers()) {
    return false;
  }
  native_window_->SwapBuffers();
  return true;
}

bool SurfaceGl::GLContextPresentWithInfo(const FlutterPresentInfo* info) const {
  NotifyWillSwap();
  if (!onscreen_surface_->SwapBuffers(info)) {
    return false;
  }
  native_window_->SwapBuffers();
  return true;
}

void SurfaceGl::PopulateExistingDamage(const intptr_t fbo_id,
                                       FlutterDamage* existing_damage) const {
  onscreen_surface_->PopulateExistingDamage(fbo_id, existing_damage);
}

void SurfaceGl::NotifyWillSwap() const {
  int32_t width_px = 0;
  int32_t height_px = 0;
  if (native_window_ && onscreen_surface_->QuerySize(&width_px, &height_px)) {
    native_window_->WillSwapBuffers(width_px, height_px);
  }
}

uint32_t SurfaceGl::GLContextFBO() const {
  return 0;
}

void* SurfaceGl::GlProcResolver(const char* name) const {
  return context_->GlProcResolver(name);
}

}  // namespace flutter
