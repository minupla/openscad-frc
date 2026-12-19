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

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct OcctStepMeshResult {
  bool ok = false;
  std::string error;
  std::string occt_version;
  std::vector<std::string> source_length_units;
  std::vector<std::array<double, 3>> vertices;
  std::vector<std::array<int, 3>> triangles;
  std::vector<std::array<float, 4>> colors;
  std::vector<int32_t> color_indices;  // -1 when uncolored; empty if no colors
  struct ComponentInfo {
    std::string name;
    std::string path;
  };
  std::vector<ComponentInfo> components;
};

struct OcctStepWriteResult {
  bool ok = false;
  std::string error;
  std::string step_bytes;
};

OcctStepMeshResult occtReadStepFile(const std::string& filename, double linDefl, double angDefl,
                                    const std::string& filterLower);

OcctStepWriteResult occtWriteStepSolid(const std::vector<std::array<double, 3>>& vertices,
                                       const std::vector<std::array<int, 3>>& triangles,
                                       const std::string& productName);
