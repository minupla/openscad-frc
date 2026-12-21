/*
 *  OpenSCAD (www.openscad.org)
 *  Copyright (C) 2026      The OpenSCAD Developers
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  As a special exception, you have permission to link this program
 *  with the CGAL library and distribute executables, as long as you
 *  follow the requirements of the GNU GPL in regard to all of the
 *  software in the executable aside from CGAL itself.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

/*!
 * Offscreen promotional studio renderer built on a two-pass OpenGL pipeline:
 *   1. Opaque pass writing color + depth with 3-point + hemisphere studio lighting and
 *      material-aware specular response.
 *   2. Translucent glass/polycarbonate pass with depth testing enabled and depth writes disabled,
 *      adding Schlick Fresnel rim highlights so internal assembly details remain sharp and clear.
 * Includes radial studio backdrop presets, soft floor contact shadow, optional reflection,
 * and configurable 1x-4x supersampling (SSAA) downsample to PNG.
 */

#pragma once

#include <cstdint>
#include <ostream>
#include <string>

#include "core/Tree.h"
#include "glview/Camera.h"

class OffscreenView;

struct StudioRenderOptions {
  uint32_t width = 1920;
  uint32_t height = 1080;
  int ssaa = 2;                          // 1..4 supersampling factor (clamped to GL limits)
  std::string backdrop =
    "studio_dark";  // studio_dark | studio_light | studio_crimson | rebels_red | transparent
  std::string lighting = "three_point";  // three_point | dramatic | bright
  bool floor_shadow = true;
  bool floor_reflection = false;
  bool show_edges = false;

  static bool isValidBackdrop(const std::string& b);
  static bool isValidLighting(const std::string& l);
};

/*!
 * Render a fully-lit promotional studio shot (with 3-point + hemisphere studio lighting,
 * material-aware metallic/polycarbonate specular & Fresnel highlights, soft floor contact
 * shadow, optional reflection, and SSAA) into PNG bytes on `output`.
 *
 * If `reuseView` is non-null, reuses its OpenGL context (caller guarantees it belongs to
 * the calling thread). Returns false and populates `outError` on failure.
 */
bool renderStudioPng(Tree& tree, Camera cam, const StudioRenderOptions& opts, std::ostream& output,
                     std::string& outError, OffscreenView *reuseView = nullptr);
