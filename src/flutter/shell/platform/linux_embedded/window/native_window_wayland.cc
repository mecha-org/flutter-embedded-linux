// Copyright 2021 Sony Corporation. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "flutter/shell/platform/linux_embedded/window/native_window_wayland.h"

#include <algorithm>
#include <cmath>

#include "flutter/shell/platform/linux_embedded/logger.h"
#include "wayland/protocols/viewporter-client-protocol.h"

namespace flutter {

NativeWindowWayland::NativeWindowWayland(wl_compositor* compositor,
                                         const size_t width_px,
                                         const size_t height_px,
                                         bool enable_vsync) {
  surface_ = wl_compositor_create_surface(compositor);
  if (!surface_) {
    ELINUX_LOG(ERROR) << "Failed to create the compositor surface.";
    return;
  }

  window_ = wl_egl_window_create(surface_, width_px, height_px);
  if (!window_) {
    ELINUX_LOG(ERROR) << "Failed to create the EGL window.";
    return;
  }

  // The offscreen (resource) surface will not be mapped, but needs to be a
  // wl_surface because ONLY window EGL surfaces are supported on Wayland.
  {
    surface_offscreen_ = wl_compositor_create_surface(compositor);
    if (!surface_offscreen_) {
      ELINUX_LOG(ERROR)
          << "Failed to create the compositor surface for off-screen.";
      return;
    }

    window_offscreen_ = wl_egl_window_create(surface_offscreen_, 1, 1);
    if (!window_offscreen_) {
      ELINUX_LOG(ERROR) << "Failed to create the EGL window for offscreen.";
      return;
    }
  }

  enable_vsync_ = enable_vsync;
  width_ = width_px;
  height_ = height_px;
  valid_ = true;
}

NativeWindowWayland::~NativeWindowWayland() {
  if (window_) {
    wl_egl_window_destroy(window_);
    window_ = nullptr;
  }

  if (window_offscreen_) {
    wl_egl_window_destroy(window_offscreen_);
    window_offscreen_ = nullptr;
  }

  if (surface_) {
    wl_surface_destroy(surface_);
    surface_ = nullptr;
  }

  if (surface_offscreen_) {
    wl_surface_destroy(surface_offscreen_);
    surface_offscreen_ = nullptr;
  }
}

bool NativeWindowWayland::Resize(const size_t width_px,
                                 const size_t height_px) {
  if (!valid_) {
    ELINUX_LOG(ERROR) << "Failed to resize the window.";
    return false;
  }
  wl_egl_window_resize(window_, width_px, height_px, 0, 0);

  width_ = width_px;
  height_ = height_px;
  return true;
}

void NativeWindowWayland::SetViewport(wp_viewport* viewport,
                                      double surface_scale) {
  std::lock_guard<std::mutex> lock(viewport_mutex_);
  if (viewport_ && viewport != viewport_) {
    destination_width_ = -1;
    destination_height_ = -1;
  }
  viewport_ = viewport;
  surface_scale_ = surface_scale;
}

void NativeWindowWayland::WillSwapBuffers(int32_t width_px,
                                          int32_t height_px) {
  std::lock_guard<std::mutex> lock(viewport_mutex_);
  if (!viewport_) {
    return;
  }
  int32_t width = -1;
  int32_t height = -1;
  if (surface_scale_ > 0) {
    width = std::max(1, static_cast<int32_t>(
                            std::lround(width_px / surface_scale_)));
    height = std::max(1, static_cast<int32_t>(
                             std::lround(height_px / surface_scale_)));
  }
  if (width == destination_width_ && height == destination_height_) {
    return;
  }
  // Double-buffered: applies with the commit eglSwapBuffers makes next.
  wp_viewport_set_destination(viewport_, width, height);
  destination_width_ = width;
  destination_height_ = height;
}

}  // namespace flutter
