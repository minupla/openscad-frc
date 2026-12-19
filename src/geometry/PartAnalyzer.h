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
 * Physical engineering analysis for assemblies annotated with `part()` nodes:
 *   - Built-in material density table + XML `.sldmat` loader.
 *   - Grouped Bill of Materials, per-part and total mass (g/kg/lb), and composite Center of Gravity.
 *   - Broad-phase AABB + narrow-phase Manifold boolean interference & clearance checks.
 *   - Bounding-envelope / ground-plane verification and one-pass named part export.
 */

#pragma once

#include <Eigen/Core>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "geometry/Geometry.h"
#include "geometry/linalg.h"
#include "json/json.hpp"

class GeometryEvaluator;
class Tree;

struct PartMaterialInfo {
  std::string canonical_name;
  double density_g_cm3;
  std::string category;
};

/*!
 * Look up a built-in material by name or alias (case-, space-, underscore-, and hyphen-insensitive).
 */
std::optional<PartMaterialInfo> lookupPartMaterial(const std::string& name);

/*!
 * Return the full built-in material density table (plus any loaded .sldmat materials) as JSON.
 */
nlohmann::json listPartMaterials();

/*!
 * Load custom material definitions from an XML .sldmat library file (UTF-8 or UTF-16LE/BE).
 * Mass density values in kg/m^3 are converted to g/cm^3.
 */
bool loadSldmatMaterials(const std::filesystem::path& path, size_t& loaded_count, std::string& error);

struct PartInstance {
  size_t instance_index = 0;
  std::string part_name;
  std::vector<std::string> assembly_path;
  std::string material;
  std::string canonical_material;
  std::optional<double> density_g_cm3;
  std::string process;
  std::optional<double> thickness_mm;
  std::optional<double> infill;
  std::optional<double> mass_override_g;
  std::string part_number;
  std::string vendor;
  bool is_background = false;
  bool exclude_from_bom = false;
  bool exclude_from_collision = false;

  Transform3d world_matrix = Transform3d::Identity();
  std::shared_ptr<const Geometry> local_geom;
  std::shared_ptr<const Geometry> world_geom;
  nlohmann::json local_metrics;
  nlohmann::json world_metrics;

  BoundingBox local_bbox;
  BoundingBox world_bbox;
  double volume_mm3 = 0.0;
  double surface_area_mm2 = 0.0;
  double effective_volume_mm3 = 0.0;
  double mass_g = 0.0;
  double mass_lb = 0.0;
  Eigen::Vector3d world_cog = Eigen::Vector3d::Zero();
};

struct ExtractedParts {
  std::vector<PartInstance> instances;
  std::vector<std::string> warnings;
};

/*!
 * Traverse the OpenSCAD node tree, resolve world transforms, evaluate leaf part() geometries,
 * and compute physical mass/volume/CoG properties.
 */
ExtractedParts extractParts(const Tree& tree, GeometryEvaluator& evaluator);

/*!
 * Generate a grouped Bill of Materials, composite Center of Gravity, material/process breakdowns,
 * optional CSV/Markdown output, and optional weight-limit check.
 */
nlohmann::json generateBomReport(const ExtractedParts& parts, const std::filesystem::path& base_dir,
                                 const nlohmann::json& options = nlohmann::json::object());

/*!
 * Perform broad-phase AABB + narrow-phase Manifold intersection (and optional minimum clearance)
 * checks across active 3D part() instances.
 */
nlohmann::json checkInterference(const ExtractedParts& parts,
                                 const nlohmann::json& options = nlohmann::json::object());

/*!
 * Verify overall assembly and individual part() instances against frame perimeter,
 * extension envelope, height limit, and carpet ground plane.
 */
nlohmann::json checkFramePerimeter(const ExtractedParts& parts,
                                   const std::shared_ptr<const Geometry>& root_geom,
                                   const nlohmann::json& options);

/*!
 * Export named part() geometries in one pass (in local or world coordinates) to STL/3MF/OBJ/OFF/DXF/SVG.
 */
nlohmann::json exportNamedParts(const ExtractedParts& parts, const std::filesystem::path& base_dir,
                                const std::string& source_name, const nlohmann::json& options);
