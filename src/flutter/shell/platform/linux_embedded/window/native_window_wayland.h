// Copyright 2021 Sony Corporation. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef FLUTTER_SHELL_PLATFORM_LINUX_EMBEDDED_WINDOW_NATIVE_WINDOW_WAYLAND_H_
#define FLUTTER_SHELL_PLATFORM_LINUX_EMBEDDED_WINDOW_NATIVE_WINDOW_WAYLAND_H_

#include <wayland-egl.h>

#include <atomic>
#include <mutex>

struct wp_viewport;

#include "flutter/shell/platform/linux_embedded/window/native_window.h"

namespace flutter {

class NativeWindowWayland : public NativeWindow {
 public:
  // @param[in] width_px       Physical width of the window.
  // @param[in] height_px      Physical height of the window.
  NativeWindowWayland(wl_compositor* compositor,
                      const size_t width_px,
                      const size_t height_px,
                      bool enable_vsync);
  ~NativeWindowWayland();

  // |NativeWindow|
  bool Resize(const size_t width_px, const size_t height_px) override;

  wl_surface* Surface() const { return surface_; }

  // |NativeWindow|
  void WillSwapBuffers(int32_t width_px, int32_t height_px) override;

  // Maps each frame to |viewport| at buffer size / |surface_scale|, set with
  // the frame itself so the compositor never shows a buffer at another
  // frame's size (a stretched frame while the window resizes). A null
  // viewport or scale 0 leaves the surface unscaled.
  void SetViewport(wp_viewport* viewport, double surface_scale);

 private:
  std::mutex viewport_mutex_;
  wp_viewport* viewport_ = nullptr;
  double surface_scale_ = 0;
  // The destination last sent, in surface coordinates; -1 when unset.
  int32_t destination_width_ = -1;
  int32_t destination_height_ = -1;

  wl_surface* surface_ = nullptr;
  wl_surface* surface_offscreen_ = nullptr;
};

}  // namespace flutter

#endif  // FLUTTER_SHELL_PLATFORM_LINUX_EMBEDDED_WINDOW_NATIVE_WINDOW_WAYLAND_H_
