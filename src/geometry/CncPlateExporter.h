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
 * 2D CNC / laser / waterjet plate exporter producing layered DXF and SVG toolpaths.
 *
 * Detects the dominant flat plate axis (or auto-orients tilted plates), slices perimeter,
 * through-hole, and pocket depth bands via Manifold, optionally applies dogbone / T-bone
 * internal corner reliefs and kerf compensation, and emits color-coded layers per operation.
 */

#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "geometry/Geometry.h"
#include "geometry/PartAnalyzer.h"
#include "io/export.h"
#include "json/json.hpp"

struct CncPlateOptions {
  std::string orient = "auto";    // auto | xy | xz | yz | none
  std::string units = "mm";       // mm | in
  double tool_diameter_mm = 0.0;  // Endmill/cutter diameter (mm); required for dogbone/tbone reliefs
  std::string corner_relief = "none";  // none | dogbone | tbone
  double relief_overcut_mm = 0.05;     // Extra overcut past the corner vertex (mm)
  std::string relief_layers = "all";   // all | inner | pockets | holes
  double kerf_mm = 0.0;                // Total kerf width compensation (mm); offsets +/- kerf/2
  double min_turn_angle_deg = 45.0;    // Minimum corner turn angle (deg) to receive relief
  double z_tolerance_mm = 0.05;        // Z-level clustering tolerance (mm)
  double min_feature_area_mm2 = 0.1;   // Ignore sliver features smaller than this area (mm^2)
  bool export_svg = false;             // Also write a color-coded preview SVG alongside the DXF
};

struct CncPlateExportResult {
  bool ok = false;
  std::string error;
  std::string dxf_path;
  std::string svg_path;
  std::vector<DxfLayer> layers;
  nlohmann::json report;
};

/*!
 * Orient a 3D plate to XY (pockets facing +Z), slice across all Z feature planes,
 * classify OUTLINE / THROUGH_HOLES / POCKET_* / BACK_POCKET_* layers, apply optional
 * kerf compensation and dogbone/T-bone reliefs, and write a layered DXF (and optional SVG).
 */
CncPlateExportResult exportSingleCncPlate(const std::shared_ptr<const Geometry>& geom,
                                          const std::string& plate_name,
                                          const std::filesystem::path& out_dxf_path,
                                          const CncPlateOptions& opts,
                                          std::optional<double> declared_thickness_mm = std::nullopt);

/*!
 * Export CNC/laser/waterjet 2D plate DXFs (and optional SVGs) from an OpenSCAD model's
 * process="cnc" (or filtered) part() instances, or from root_geom directly if no part()s exist.
 */
nlohmann::json exportCncPlates(const ExtractedParts& parts,
                               const std::shared_ptr<const Geometry>& root_geom,
                               const std::filesystem::path& base_dir, const std::string& source_name,
                               const nlohmann::json& options);
