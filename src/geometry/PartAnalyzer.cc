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

#include "geometry/PartAnalyzer.h"

#include <Eigen/Geometry>
#include <algorithm>
#include <array>
#include <boost/algorithm/string/case_conv.hpp>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/CgalAdvNode.h"
#include "core/CsgOpNode.h"
#include "core/LinearExtrudeNode.h"
#include "core/ModuleInstantiation.h"
#include "core/PartNode.h"
#include "core/ProjectionNode.h"
#include "core/RotateExtrudeNode.h"
#include "core/TransformNode.h"
#include "core/Tree.h"
#include "core/enums.h"
#include "core/node.h"
#include "geometry/Geometry.h"
#include "geometry/GeometryEvaluator.h"
#include "geometry/GeometryInspector.h"
#include "geometry/PolySet.h"
#include "geometry/Polygon2d.h"
#include "geometry/linalg.h"
#include "glview/Camera.h"
#include "io/export.h"
#include "io/fileutils.h"
#ifdef ENABLE_MANIFOLD
#include <manifold/manifold.h>

#include "geometry/manifold/ManifoldGeometry.h"
#include "geometry/manifold/manifoldutils.h"
#endif

namespace fs = std::filesystem;

namespace {

constexpr double MM_PER_INCH = 25.4;
constexpr double GRAMS_PER_LB = 453.59237;
constexpr double DEFAULT_SHELL_WALL_MM = 1.6;

struct MaterialDef {
  const char *canonical;
  double density;
  const char *category;
  std::vector<const char *> aliases;
};

const std::vector<MaterialDef>& builtinMaterialTable()
{
  static const std::vector<MaterialDef> table = {
    {"6061-Al", 2.70, "metal", {"6061", "6061-t6", "al", "aluminum", "aluminium"}},
    {"6063-Al", 2.70, "metal", {"6063", "6063-t6", "6063-t5"}},
    {"4032-Al", 2.68, "metal", {"4032", "4032-t6"}},
    {"7075-Al", 2.81, "metal", {"7075", "7075-t6"}},
    {"5052-Al", 2.68, "metal", {"5052", "5052-h32"}},
    {"polycarbonate", 1.20, "plastic", {"pc", "lexan", "makrolon"}},
    {"acrylic", 1.18, "plastic", {"pmma", "plexiglass", "acrylic (medium-high impact)"}},
    {"delrin", 1.41, "plastic", {"acetal", "pom"}},
    {"hdpe", 0.97, "plastic", {"polyethylene", "polyethylene cross-linked", "xlpe", "ldpe"}},
    {"uhmw", 0.94, "plastic", {"uhmwpe"}},
    {"coroplast", 0.30, "plastic", {"corrugated-plastic", "corrugated paper", "corrugated"}},
    {"plastic", 1.15, "plastic", {"custom plastic", "generic plastic"}},
    {"pc-blend", 1.22, "3dp", {"pcblend", "prusa-pc-blend"}},
    {"abs", 1.04, "3dp", {"abs-pc", "abspc", "abs pc"}},
    {"asa", 1.07, "3dp", {}},
    {"pla", 1.24, "3dp", {"pla+"}},
    {"petg", 1.27, "3dp", {"petg-cf"}},
    {"pet", 1.38, "plastic", {"polyethylene terephthalate", "mylar"}},
    {"ptfe", 2.20, "plastic", {"teflon"}},
    {"pbt", 1.31, "plastic", {"polybutylene terephthalate"}},
    {"rubber", 1.15, "elastomer", {"epdm", "neoprene", "natural-rubber", "urethane"}},
    {"silicone", 1.20, "elastomer", {"silicon rubber", "silicone rubber", "silicon-rubber"}},
    {"tpu", 1.21, "3dp", {"tpu-95a", "95a"}},
    {"nylon", 1.14, "3dp", {"pa6", "pa12"}},
    {"pa-cf", 1.22, "3dp", {"nylon-cf", "pa6-cf", "pa12-cf", "onyx"}},
    {"carbon-fiber", 1.60, "composite", {"cf", "cf-plate", "cfrp"}},
    {"steel",
     7.85,
     "metal",
     {"mild-steel", "1018", "4140", "chromoly", "alloy-steel", "plain carbon steel"}},
    {"stainless", 8.00, "metal", {"stainless-steel", "304", "316", "18-8"}},
    {"brass", 8.50, "metal", {}},
    {"copper", 8.96, "metal", {}},
    {"wood", 0.65, "wood", {"plywood", "birch-ply", "baltic-birch", "pine", "mdf"}},
    {"foam", 0.035, "foam", {"pe-foam", "closed-cell-foam"}},
    // Common FDM 3D-printed infill density presets
    {"100% FILL PLA", 1.25, "3dp", {}},
    {"70% FILL PLA", 0.94, "3dp", {}},
    {"50% FILL PLA", 0.69, "3dp", {}},
    {"30% FILL PLA", 0.44, "3dp", {}},
    {"15% FILL PLA", 0.25, "3dp", {}},
    {"100% FILL PETG", 1.38, "3dp", {}},
    {"70% FILL PETG", 1.04, "3dp", {}},
    {"50% FILL PETG", 0.76, "3dp", {}},
    {"30% FILL PETG", 0.485, "3dp", {}},
    {"15% FILL PETG", 0.276, "3dp", {}},
    {"100% FILL ABS", 1.21, "3dp", {}},
    {"70% FILL ABS", 0.91, "3dp", {}},
    {"50% FILL ABS", 0.67, "3dp", {}},
    {"30% FILL ABS", 0.425, "3dp", {}},
    {"15% FILL ABS", 0.245, "3dp", {}},
    {"100% FILL NYLON", 1.15, "3dp", {}},
    {"75% FILL NYLON", 0.865, "3dp", {}},
    {"50% FILL NYLON", 0.635, "3dp", {}},
    {"30% FILL NYLON", 0.405, "3dp", {}},
    {"15% FILL NYLON", 0.230, "3dp", {}},
    {"100% FILL PC BLEND", 1.22, "3dp", {}},
    {"75% FILL PC BLEND", 0.915, "3dp", {}},
    {"50% FILL PC BLEND", 0.675, "3dp", {}},
    {"30% FILL PC BLEND", 0.427, "3dp", {}},
    {"15% FILL PC BLEND", 0.245, "3dp", {}},
  };
  return table;
}

std::string normalizeMaterialKey(const std::string& raw)
{
  std::string out;
  out.reserve(raw.size());
  for (const unsigned char ch : raw) {
    if (std::isalnum(ch) || ch == '+') {
      out.push_back(static_cast<char>(std::tolower(ch)));
    }
  }
  return out;
}

std::map<std::string, PartMaterialInfo>& runtimeMaterialsMap()
{
  static std::map<std::string, PartMaterialInfo> customMap;
  return customMap;
}

std::string decodeUtf16ToUtf8IfNeeded(const std::string& bytes)
{
  if (bytes.size() >= 2) {
    const unsigned char b0 = static_cast<unsigned char>(bytes[0]);
    const unsigned char b1 = static_cast<unsigned char>(bytes[1]);
    const bool isLeBom = (b0 == 0xFF && b1 == 0xFE);
    const bool isBeBom = (b0 == 0xFE && b1 == 0xFF);
    const bool looksLeNoBom =
      (!isLeBom && !isBeBom && bytes.size() >= 4 && bytes[0] == '<' && bytes[1] == '\0');
    if (isLeBom || isBeBom || looksLeNoBom) {
      const size_t start = (isLeBom || isBeBom) ? 2 : 0;
      const bool bigEndian = isBeBom;
      std::string out;
      out.reserve(bytes.size() / 2);
      auto readU16 = [&](size_t idx) -> uint16_t {
        const uint16_t c0 = static_cast<unsigned char>(bytes[idx]);
        const uint16_t c1 = static_cast<unsigned char>(bytes[idx + 1]);
        return bigEndian ? ((c0 << 8) | c1) : (c0 | (c1 << 8));
      };
      for (size_t i = start; i + 1 < bytes.size(); i += 2) {
        uint32_t cp = readU16(i);
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 3 < bytes.size()) {
          const uint16_t lo = readU16(i + 2);
          if (lo >= 0xDC00 && lo <= 0xDFFF) {
            cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
            i += 2;
          }
        }
        if (cp < 0x80) {
          out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
          out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
          out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
          out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
          out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
          out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
          out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
          out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
          out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
          out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
      }
      return out;
    }
  }
  if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
      static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF) {
    return bytes.substr(3);
  }
  return bytes;
}

std::optional<std::string> extractXmlAttr(const std::string& tag, const std::string& attrName)
{
  const std::string needle = attrName + "=";
  size_t pos = 0;
  while ((pos = tag.find(needle, pos)) != std::string::npos) {
    if (pos > 0 && !std::isspace(static_cast<unsigned char>(tag[pos - 1]))) {
      pos += needle.size();
      continue;
    }
    const size_t qpos = pos + needle.size();
    if (qpos >= tag.size()) return std::nullopt;
    const char quote = tag[qpos];
    if (quote != '"' && quote != '\'') {
      pos = qpos;
      continue;
    }
    const size_t endq = tag.find(quote, qpos + 1);
    if (endq == std::string::npos) return std::nullopt;
    return tag.substr(qpos + 1, endq - qpos - 1);
  }
  return std::nullopt;
}

bool hasDescendantPartNode(const AbstractNode& node)
{
  for (const auto& child : node.getChildren()) {
    if (!child) continue;
    if (dynamic_cast<const PartNode *>(child.get()) != nullptr) {
      return true;
    }
    if (hasDescendantPartNode(*child)) {
      return true;
    }
  }
  return false;
}

std::shared_ptr<const Geometry> transformGeometryToWorld(
  const std::shared_ptr<const Geometry>& localGeom, const Transform3d& worldMatrix)
{
  if (!localGeom || localGeom->isEmpty()) {
    return localGeom;
  }

  if (localGeom->getDimension() == 2) {
    if (const auto poly = std::dynamic_pointer_cast<const Polygon2d>(localGeom)) {
      auto copy = std::make_shared<Polygon2d>(*poly);
      Transform2d mat2d = Transform2d::Identity();
      mat2d.matrix()(0, 0) = worldMatrix(0, 0);
      mat2d.matrix()(0, 1) = worldMatrix(0, 1);
      mat2d.matrix()(0, 2) = worldMatrix(0, 3);
      mat2d.matrix()(1, 0) = worldMatrix(1, 0);
      mat2d.matrix()(1, 1) = worldMatrix(1, 1);
      mat2d.matrix()(1, 2) = worldMatrix(1, 3);
      copy->transform(mat2d);
      return copy;
    }
    return localGeom;
  }

#ifdef ENABLE_MANIFOLD
  if (const auto mani = ManifoldUtils::createManifoldFromGeometry(localGeom)) {
    auto copy = std::make_shared<ManifoldGeometry>(*mani);
    copy->transform(worldMatrix);
    return copy;
  }
#endif
  if (const auto ps = std::dynamic_pointer_cast<const PolySet>(localGeom)) {
    auto copy = std::make_shared<PolySet>(*ps);
    copy->transform(worldMatrix);
    return copy;
  }
  return localGeom;
}

void traverseParts(const std::shared_ptr<const AbstractNode>& node, GeometryEvaluator& evaluator,
                   const Transform3d& worldMatrix, bool inheritedBg, bool insideUnsupportedParent,
                   std::vector<std::string>& assemblyPath, ExtractedParts& out)
{
  if (!node) return;

  const bool isBg = inheritedBg || (node->modinst && node->modinst->isBackground());

  if (const auto *pnode = dynamic_cast<const PartNode *>(node.get())) {
    if (insideUnsupportedParent) {
      out.warnings.push_back("part(\"" + pnode->part_name +
                             "\") is inside a difference/intersection/extrude node; "
                             "its standalone metrics may not match boolean-clipped output.");
    }

    if (hasDescendantPartNode(*pnode)) {
      assemblyPath.push_back(pnode->part_name.empty() ? "unnamed" : pnode->part_name);
      for (const auto& child : pnode->getChildren()) {
        traverseParts(child, evaluator, worldMatrix, isBg, insideUnsupportedParent, assemblyPath, out);
      }
      assemblyPath.pop_back();
      return;
    }

    PartInstance inst;
    inst.instance_index = out.instances.size();
    inst.part_name =
      pnode->part_name.empty() ? ("part_" + std::to_string(inst.instance_index)) : pnode->part_name;
    inst.assembly_path = assemblyPath;
    inst.material = pnode->material;
    inst.process = pnode->process;
    inst.thickness_mm = pnode->thickness_mm;
    inst.infill = pnode->infill;
    inst.mass_override_g = pnode->mass_override_g;
    inst.part_number = pnode->part_number;
    inst.vendor = pnode->vendor;
    inst.is_background = isBg;
    inst.exclude_from_bom = pnode->exclude_from_bom;
    inst.exclude_from_collision = pnode->exclude_from_collision;
    inst.world_matrix = worldMatrix;

    if (pnode->density_g_cm3) {
      inst.density_g_cm3 = pnode->density_g_cm3;
      inst.canonical_material = pnode->material;
    } else if (!pnode->material.empty()) {
      const auto mat = lookupPartMaterial(pnode->material);
      if (mat) {
        inst.canonical_material = mat->canonical_name;
        inst.density_g_cm3 = mat->density_g_cm3;
      } else {
        inst.canonical_material = pnode->material;
        if (!pnode->mass_override_g) {
          out.warnings.push_back("Unknown material '" + pnode->material + "' on part '" +
                                 inst.part_name +
                                 "'; specify density= or mass_g= for mass calculation.");
        }
      }
    }

    inst.local_geom = evaluator.evaluateGeometry(*pnode, true);
    inst.world_geom = transformGeometryToWorld(inst.local_geom, worldMatrix);
    inst.local_metrics = inspectGeometry(inst.local_geom);
    inst.world_metrics = inspectGeometry(inst.world_geom);

    if (inst.local_geom && !inst.local_geom->isEmpty()) {
      inst.local_bbox = inst.local_geom->getBoundingBox();
    }
    if (inst.world_geom && !inst.world_geom->isEmpty()) {
      inst.world_bbox = inst.world_geom->getBoundingBox();
      inst.world_cog = inst.world_bbox.center();
    }

    if (inst.world_metrics.contains("volume_mm3") && inst.world_metrics["volume_mm3"].is_number()) {
      inst.volume_mm3 = inst.world_metrics["volume_mm3"].get<double>();
    }
    if (inst.world_metrics.contains("surface_area_mm2") &&
        inst.world_metrics["surface_area_mm2"].is_number()) {
      inst.surface_area_mm2 = inst.world_metrics["surface_area_mm2"].get<double>();
    }
    if (inst.world_metrics.contains("center_of_gravity") &&
        inst.world_metrics["center_of_gravity"].is_array() &&
        inst.world_metrics["center_of_gravity"].size() == 3) {
      const auto& c = inst.world_metrics["center_of_gravity"];
      inst.world_cog = Eigen::Vector3d(c[0].get<double>(), c[1].get<double>(), c[2].get<double>());
    }

    inst.effective_volume_mm3 = inst.volume_mm3;
    if (inst.infill && *inst.infill < 1.0 && inst.volume_mm3 > 0.0) {
      const double shellMm3 = std::min(inst.volume_mm3, inst.surface_area_mm2 * DEFAULT_SHELL_WALL_MM);
      inst.effective_volume_mm3 = shellMm3 + (*inst.infill) * (inst.volume_mm3 - shellMm3);
    }

    if (inst.mass_override_g) {
      inst.mass_g = *inst.mass_override_g;
    } else if (inst.density_g_cm3 && inst.effective_volume_mm3 > 0.0) {
      inst.mass_g = (inst.effective_volume_mm3 / 1000.0) * (*inst.density_g_cm3);
    }
    inst.mass_lb = inst.mass_g / GRAMS_PER_LB;

    out.instances.push_back(std::move(inst));
    return;
  }

  Transform3d nextMatrix = worldMatrix;
  if (const auto *tnode = dynamic_cast<const TransformNode *>(node.get())) {
    if (!matrix_contains_infinity(tnode->matrix) && !matrix_contains_nan(tnode->matrix)) {
      nextMatrix = worldMatrix * tnode->matrix;
    }
  }

  bool nextUnsupported = insideUnsupportedParent;
  if (const auto *csg = dynamic_cast<const CsgOpNode *>(node.get())) {
    if (csg->type == OpenSCADOperator::DIFFERENCE || csg->type == OpenSCADOperator::INTERSECTION) {
      nextUnsupported = true;
    }
  } else if (dynamic_cast<const LinearExtrudeNode *>(node.get()) ||
             dynamic_cast<const RotateExtrudeNode *>(node.get()) ||
             dynamic_cast<const ProjectionNode *>(node.get()) ||
             dynamic_cast<const CgalAdvNode *>(node.get())) {
    nextUnsupported = true;
  }

  for (const auto& child : node->getChildren()) {
    traverseParts(child, evaluator, nextMatrix, isBg, nextUnsupported, assemblyPath, out);
  }
}

std::string csvEscape(const std::string& val)
{
  bool needsQuotes = val.find_first_of(",\"\r\n") != std::string::npos;
  if (!needsQuotes) return val;
  std::string out = "\"";
  for (const char ch : val) {
    if (ch == '"') out += "\"\"";
    else out.push_back(ch);
  }
  out.push_back('"');
  return out;
}

std::string formatFixed(double v, int prec = 2)
{
  std::ostringstream oss;
  oss.imbue(std::locale::classic());
  oss << std::fixed << std::setprecision(prec) << v;
  return oss.str();
}

std::string sanitizeToken(const std::string& s)
{
  std::string out;
  out.reserve(s.size());
  for (const unsigned char ch : s) {
    if (std::isalnum(ch) || ch == '-' || ch == '_') {
      out.push_back(static_cast<char>(ch));
    } else {
      out.push_back('_');
    }
  }
  return out.empty() ? "part" : out;
}

bool aabbOverlaps(const BoundingBox& a, const BoundingBox& b, double margin)
{
  if (a.isEmpty() || b.isEmpty()) return false;
  return (a.max().x() + margin >= b.min().x()) && (b.max().x() + margin >= a.min().x()) &&
         (a.max().y() + margin >= b.min().y()) && (b.max().y() + margin >= a.min().y()) &&
         (a.max().z() + margin >= b.min().z()) && (b.max().z() + margin >= a.min().z());
}

// Exact squared distance from point P to triangle ABC (Ericson, Real-Time Collision Detection)
double pointTriangleDistSq(const Eigen::Vector3d& p, const Eigen::Vector3d& a, const Eigen::Vector3d& b,
                           const Eigen::Vector3d& c)
{
  const Eigen::Vector3d ab = b - a;
  const Eigen::Vector3d ac = c - a;
  const Eigen::Vector3d ap = p - a;

  const double d1 = ab.dot(ap);
  const double d2 = ac.dot(ap);
  if (d1 <= 0.0 && d2 <= 0.0) return (p - a).squaredNorm();

  const Eigen::Vector3d bp = p - b;
  const double d3 = ab.dot(bp);
  const double d4 = ac.dot(bp);
  if (d3 >= 0.0 && d4 <= d3) return (p - b).squaredNorm();

  const double vc = d1 * d4 - d3 * d2;
  if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) {
    const double v = d1 / (d1 - d3);
    return (p - (a + v * ab)).squaredNorm();
  }

  const Eigen::Vector3d cp = p - c;
  const double d5 = ab.dot(cp);
  const double d6 = ac.dot(cp);
  if (d6 >= 0.0 && d5 <= d6) return (p - c).squaredNorm();

  const double vb = d5 * d2 - d1 * d6;
  if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) {
    const double w = d2 / (d2 - d6);
    return (p - (a + w * ac)).squaredNorm();
  }

  const double va = d3 * d6 - d5 * d4;
  if (va <= 0.0 && (d4 - d3) >= 0.0 && (d5 - d6) >= 0.0) {
    const double w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
    return (p - (b + w * (c - b))).squaredNorm();
  }

  const double denom = 1.0 / (va + vb + vc);
  const double v = vb * denom;
  const double w = vc * denom;
  return (p - (a + ab * v + ac * w)).squaredNorm();
}

// Exact squared distance between 3D line segments p1-q1 and p2-q2
double segmentSegmentDistSq(const Eigen::Vector3d& p1, const Eigen::Vector3d& q1,
                            const Eigen::Vector3d& p2, const Eigen::Vector3d& q2)
{
  const Eigen::Vector3d d1 = q1 - p1;
  const Eigen::Vector3d d2 = q2 - p2;
  const Eigen::Vector3d r = p1 - p2;
  const double a = d1.dot(d1);
  const double e = d2.dot(d2);
  const double f = d2.dot(r);

  double s = 0.0;
  double t = 0.0;
  if (a <= 1e-18 && e <= 1e-18) {
    return (p1 - p2).squaredNorm();
  }
  if (a <= 1e-18) {
    t = std::clamp(f / e, 0.0, 1.0);
  } else {
    const double c = d1.dot(r);
    if (e <= 1e-18) {
      s = std::clamp(-c / a, 0.0, 1.0);
    } else {
      const double b = d1.dot(d2);
      const double denom = a * e - b * b;
      s = (denom != 0.0) ? std::clamp((b * f - c * e) / denom, 0.0, 1.0) : 0.0;
      t = (b * s + f) / e;
      if (t < 0.0) {
        t = 0.0;
        s = std::clamp(-c / a, 0.0, 1.0);
      } else if (t > 1.0) {
        t = 1.0;
        s = std::clamp((b - c) / a, 0.0, 1.0);
      }
    }
  }
  const Eigen::Vector3d c1 = p1 + d1 * s;
  const Eigen::Vector3d c2 = p2 + d2 * t;
  return (c1 - c2).squaredNorm();
}

struct TriData {
  std::array<Eigen::Vector3d, 3> v;
  BoundingBox bb;
};

#ifdef ENABLE_MANIFOLD
std::vector<TriData> extractTriangles(const manifold::Manifold& mani)
{
  const auto mesh = mani.GetMeshGL64();
  std::vector<TriData> tris;
  tris.reserve(mesh.NumTri());
  for (size_t i = 0; i < mesh.NumTri(); ++i) {
    const auto idx = mesh.GetTriVerts(i);
    TriData t;
    for (int k = 0; k < 3; ++k) {
      const auto p = mesh.GetVertPos(idx[k]);
      t.v[k] = Eigen::Vector3d(p.x, p.y, p.z);
      t.bb.extend(t.v[k]);
    }
    tris.push_back(t);
  }
  return tris;
}

double triangleTriangleDistSq(const TriData& a, const TriData& b)
{
  double best = std::numeric_limits<double>::infinity();
  for (int i = 0; i < 3; ++i) {
    best = std::min(best, pointTriangleDistSq(a.v[i], b.v[0], b.v[1], b.v[2]));
    best = std::min(best, pointTriangleDistSq(b.v[i], a.v[0], a.v[1], a.v[2]));
  }
  for (int i = 0; i < 3; ++i) {
    const int ni = (i + 1) % 3;
    for (int j = 0; j < 3; ++j) {
      const int nj = (j + 1) % 3;
      best = std::min(best, segmentSegmentDistSq(a.v[i], a.v[ni], b.v[j], b.v[nj]));
    }
  }
  return best;
}

std::optional<double> computeMinClearanceMm(const manifold::Manifold& ma, const BoundingBox& bba,
                                            const manifold::Manifold& mb, const BoundingBox& bbb,
                                            double requiredClearanceMm)
{
  const auto trisA = extractTriangles(ma);
  const auto trisB = extractTriangles(mb);
  std::vector<const TriData *> candA;
  std::vector<const TriData *> candB;
  for (const auto& ta : trisA) {
    if (aabbOverlaps(ta.bb, bbb, requiredClearanceMm)) candA.push_back(&ta);
  }
  for (const auto& tb : trisB) {
    if (aabbOverlaps(tb.bb, bba, requiredClearanceMm)) candB.push_back(&tb);
  }

  double bestSq = std::numeric_limits<double>::infinity();
  for (const TriData *ta : candA) {
    for (const TriData *tb : candB) {
      if (!aabbOverlaps(ta->bb, tb->bb, requiredClearanceMm)) continue;
      bestSq = std::min(bestSq, triangleTriangleDistSq(*ta, *tb));
    }
  }
  if (!std::isfinite(bestSq)) return std::nullopt;
  return std::sqrt(bestSq);
}
#endif  // ENABLE_MANIFOLD

nlohmann::json bbox3dJson(const BoundingBox& bb)
{
  if (bb.isEmpty()) return nullptr;
  const Vector3d mn = bb.min();
  const Vector3d mx = bb.max();
  const Vector3d sz = mx - mn;
  return {
    {"min", {mn.x(), mn.y(), mn.z()}},
    {"max", {mx.x(), mx.y(), mx.z()}},
    {"size", {sz.x(), sz.y(), sz.z()}},
  };
}

}  // namespace

std::optional<PartMaterialInfo> lookupPartMaterial(const std::string& name)
{
  const std::string key = normalizeMaterialKey(name);
  if (key.empty()) return std::nullopt;
  const auto& customMap = runtimeMaterialsMap();
  const auto cit = customMap.find(key);
  if (cit != customMap.end()) {
    return cit->second;
  }
  for (const auto& def : builtinMaterialTable()) {
    if (normalizeMaterialKey(def.canonical) == key) {
      return PartMaterialInfo{def.canonical, def.density, def.category};
    }
    for (const char *alias : def.aliases) {
      if (normalizeMaterialKey(alias) == key) {
        return PartMaterialInfo{def.canonical, def.density, def.category};
      }
    }
  }
  return std::nullopt;
}

nlohmann::json listPartMaterials()
{
  nlohmann::json arr = nlohmann::json::array();
  std::set<std::string> seen;
  for (const auto& [k, info] : runtimeMaterialsMap()) {
    seen.insert(k);
    arr.push_back({
      {"name", info.canonical_name},
      {"density_g_cm3", info.density_g_cm3},
      {"category", info.category},
      {"source", "sldmat"},
      {"aliases", nlohmann::json::array()},
    });
  }
  for (const auto& def : builtinMaterialTable()) {
    if (seen.count(normalizeMaterialKey(def.canonical)) > 0) continue;
    nlohmann::json aliases = nlohmann::json::array();
    for (const char *a : def.aliases) {
      aliases.push_back(a);
    }
    arr.push_back({
      {"name", def.canonical},
      {"density_g_cm3", def.density},
      {"category", def.category},
      {"source", "builtin"},
      {"aliases", std::move(aliases)},
    });
  }
  return arr;
}

bool loadSldmatMaterials(const fs::path& path, size_t& loaded_count, std::string& error)
{
  loaded_count = 0;
  std::ifstream ifs(path, std::ios::binary);
  if (!ifs.is_open()) {
    error = "Can't open .sldmat file: " + path.generic_string();
    return false;
  }
  const std::string rawBytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
  const std::string xml = decodeUtf16ToUtf8IfNeeded(rawBytes);

  std::string currentCategory = "sldmat";
  std::string currentMaterial;
  bool inMaterial = false;
  auto& customMap = runtimeMaterialsMap();

  size_t pos = 0;
  while ((pos = xml.find('<', pos)) != std::string::npos) {
    const size_t end = xml.find('>', pos + 1);
    if (end == std::string::npos) break;
    const std::string tag = xml.substr(pos + 1, end - pos - 1);
    pos = end + 1;

    if (tag.rfind("classification", 0) == 0 &&
        (tag.size() == 14 || std::isspace(static_cast<unsigned char>(tag[14])))) {
      if (const auto cat = extractXmlAttr(tag, "name")) {
        currentCategory = *cat;
      }
    } else if (tag.rfind("/classification", 0) == 0) {
      currentCategory = "sldmat";
    } else if (tag.rfind("material", 0) == 0 &&
               (tag.size() == 8 || std::isspace(static_cast<unsigned char>(tag[8])))) {
      if (const auto mat = extractXmlAttr(tag, "name")) {
        currentMaterial = *mat;
        inMaterial = true;
      }
    } else if (tag.rfind("/material", 0) == 0) {
      currentMaterial.clear();
      inMaterial = false;
    } else if (inMaterial && tag.rfind("DENS", 0) == 0 &&
               (tag.size() == 4 || std::isspace(static_cast<unsigned char>(tag[4])))) {
      if (const auto valStr = extractXmlAttr(tag, "value")) {
        try {
          const double densKgM3 = std::stod(*valStr);
          if (densKgM3 > 0.0) {
            const std::string key = normalizeMaterialKey(currentMaterial);
            if (!key.empty()) {
              customMap[key] = PartMaterialInfo{currentMaterial, densKgM3 / 1000.0, currentCategory};
              ++loaded_count;
            }
          }
        } catch (...) {
        }
      }
    }
  }

  if (loaded_count == 0) {
    error = "No material <DENS> entries found in .sldmat file: " + path.generic_string();
    return false;
  }
  return true;
}

ExtractedParts extractParts(const Tree& tree, GeometryEvaluator& evaluator)
{
  ExtractedParts result;
  std::vector<std::string> path;
  traverseParts(tree.root(), evaluator, Transform3d::Identity(), false, false, path, result);
  return result;
}

nlohmann::json generateBomReport(const ExtractedParts& parts, const fs::path& base_dir,
                                 const nlohmann::json& options)
{
  using GroupKey = std::tuple<std::string, std::string, std::string, std::string, std::string,
                              std::string, std::string, std::string, std::string>;
  struct GroupAccum {
    const PartInstance *sample = nullptr;
    size_t quantity = 0;
    double total_mass_g = 0.0;
    double total_volume_mm3 = 0.0;
    std::set<std::string> assembly_paths;
  };

  std::map<GroupKey, GroupAccum> groups;
  size_t activeInstances = 0;
  double totalMassG = 0.0;
  double totalVolMm3 = 0.0;
  Eigen::Vector3d massWeightedCog = Eigen::Vector3d::Zero();
  Eigen::Vector3d volWeightedCog = Eigen::Vector3d::Zero();
  double massWeightSum = 0.0;
  double volWeightSum = 0.0;

  std::map<std::string, double> massByMaterial;
  std::map<std::string, double> massByProcess;

  for (const auto& inst : parts.instances) {
    if (inst.is_background || inst.exclude_from_bom) continue;
    ++activeInstances;

    const std::string matLabel = !inst.canonical_material.empty()
                                   ? inst.canonical_material
                                   : (!inst.material.empty() ? inst.material : "unspecified");
    const std::string procLabel = !inst.process.empty() ? inst.process : "unspecified";

    const GroupKey key{
      inst.part_name,
      matLabel,
      inst.density_g_cm3 ? formatFixed(*inst.density_g_cm3, 4) : "",
      procLabel,
      inst.thickness_mm ? formatFixed(*inst.thickness_mm, 3) : "",
      inst.infill ? formatFixed(*inst.infill, 4) : "",
      inst.mass_override_g ? formatFixed(*inst.mass_override_g, 4) : "",
      inst.part_number,
      inst.vendor,
    };

    auto& grp = groups[key];
    if (!grp.sample) grp.sample = &inst;
    ++grp.quantity;
    grp.total_mass_g += inst.mass_g;
    grp.total_volume_mm3 += inst.volume_mm3;

    if (!inst.assembly_path.empty()) {
      std::string p;
      for (size_t i = 0; i < inst.assembly_path.size(); ++i) {
        if (i > 0) p += "/";
        p += inst.assembly_path[i];
      }
      grp.assembly_paths.insert(std::move(p));
    }

    totalMassG += inst.mass_g;
    totalVolMm3 += inst.volume_mm3;
    if (inst.mass_g > 0.0) {
      massWeightedCog += inst.mass_g * inst.world_cog;
      massWeightSum += inst.mass_g;
    }
    if (inst.volume_mm3 > 0.0) {
      volWeightedCog += inst.volume_mm3 * inst.world_cog;
      volWeightSum += inst.volume_mm3;
    }

    massByMaterial[matLabel] += inst.mass_g;
    massByProcess[procLabel] += inst.mass_g;
  }

  Eigen::Vector3d compositeCog = Eigen::Vector3d::Zero();
  if (massWeightSum > 0.0) {
    compositeCog = massWeightedCog / massWeightSum;
  } else if (volWeightSum > 0.0) {
    compositeCog = volWeightedCog / volWeightSum;
  }

  nlohmann::json items = nlohmann::json::array();
  std::ostringstream csv;
  csv << "part_name,qty,material,density_g_cm3,process,thickness_mm,infill_pct,unit_mass_g,unit_mass_lb,"
         "total_mass_g,total_mass_lb,bbox_x_mm,bbox_y_mm,bbox_z_mm,part_number,vendor\n";

  std::ostringstream md;
  md << "| Part | Qty | Material | Process | Unit Mass (g) | Total Mass (g) | Total Mass (lb) | Size "
        "(mm) |\n";
  md << "| :--- | ---: | :--- | :--- | ---: | ---: | ---: | :--- |\n";

  for (const auto& [key, grp] : groups) {
    const PartInstance *s = grp.sample;
    const std::string& matLabel = std::get<1>(key);
    const std::string& procLabel = std::get<3>(key);
    const double unitMassG = s->mass_g;
    const double unitMassLb = unitMassG / GRAMS_PER_LB;
    const double grpMassLb = grp.total_mass_g / GRAMS_PER_LB;
    const Vector3d sz = s->local_bbox.isEmpty() ? Vector3d(Vector3d::Zero())
                                                : Vector3d(s->local_bbox.max() - s->local_bbox.min());

    nlohmann::json item = {
      {"part_name", s->part_name},
      {"quantity", grp.quantity},
      {"material", matLabel},
      {"density_g_cm3", s->density_g_cm3 ? nlohmann::json(*s->density_g_cm3) : nlohmann::json(nullptr)},
      {"process", procLabel},
      {"thickness_mm", s->thickness_mm ? nlohmann::json(*s->thickness_mm) : nlohmann::json(nullptr)},
      {"infill", s->infill ? nlohmann::json(*s->infill) : nlohmann::json(nullptr)},
      {"part_number", s->part_number},
      {"vendor", s->vendor},
      {"unit_volume_mm3", s->volume_mm3},
      {"unit_mass_g", unitMassG},
      {"unit_mass_lb", unitMassLb},
      {"total_mass_g", grp.total_mass_g},
      {"total_mass_lb", grpMassLb},
      {"unit_bbox_mm", {sz.x(), sz.y(), sz.z()}},
      {"unit_bbox_in", {sz.x() / MM_PER_INCH, sz.y() / MM_PER_INCH, sz.z() / MM_PER_INCH}},
      {"assembly_paths", std::vector<std::string>(grp.assembly_paths.begin(), grp.assembly_paths.end())},
    };
    items.push_back(std::move(item));

    csv << csvEscape(s->part_name) << "," << grp.quantity << "," << csvEscape(matLabel) << ","
        << (s->density_g_cm3 ? formatFixed(*s->density_g_cm3, 3) : "") << "," << csvEscape(procLabel)
        << "," << (s->thickness_mm ? formatFixed(*s->thickness_mm, 3) : "") << ","
        << (s->infill ? formatFixed(*s->infill * 100.0, 1) : "") << "," << formatFixed(unitMassG, 2)
        << "," << formatFixed(unitMassLb, 4) << "," << formatFixed(grp.total_mass_g, 2) << ","
        << formatFixed(grpMassLb, 4) << "," << formatFixed(sz.x(), 2) << "," << formatFixed(sz.y(), 2)
        << "," << formatFixed(sz.z(), 2) << "," << csvEscape(s->part_number) << ","
        << csvEscape(s->vendor) << "\n";

    md << "| " << s->part_name << " | " << grp.quantity << " | " << matLabel << " | " << procLabel
       << " | " << formatFixed(unitMassG, 1) << " | " << formatFixed(grp.total_mass_g, 1) << " | "
       << formatFixed(grpMassLb, 3) << " | " << formatFixed(sz.x(), 1) << " x " << formatFixed(sz.y(), 1)
       << " x " << formatFixed(sz.z(), 1) << " |\n";
  }

  nlohmann::json matBreakdown = nlohmann::json::object();
  for (const auto& [k, mg] : massByMaterial) {
    matBreakdown[k] = {{"mass_g", mg}, {"mass_lb", mg / GRAMS_PER_LB}};
  }
  nlohmann::json procBreakdown = nlohmann::json::object();
  for (const auto& [k, mg] : massByProcess) {
    procBreakdown[k] = {{"mass_g", mg}, {"mass_lb", mg / GRAMS_PER_LB}};
  }

  const double totalMassLb = totalMassG / GRAMS_PER_LB;
  nlohmann::json report = {
    {"ok", true},
    {"total_instances", activeInstances},
    {"unique_parts", groups.size()},
    {"total_volume_mm3", totalVolMm3},
    {"total_mass_g", totalMassG},
    {"total_mass_kg", totalMassG / 1000.0},
    {"total_mass_lb", totalMassLb},
    {"center_of_gravity_mm", {compositeCog.x(), compositeCog.y(), compositeCog.z()}},
    {"center_of_gravity_in",
     {compositeCog.x() / MM_PER_INCH, compositeCog.y() / MM_PER_INCH, compositeCog.z() / MM_PER_INCH}},
    {"by_material", std::move(matBreakdown)},
    {"by_process", std::move(procBreakdown)},
    {"items", std::move(items)},
    {"csv", csv.str()},
    {"markdown", md.str()},
    {"warnings", parts.warnings},
  };

  if (options.contains("weight_limit_lb") && options["weight_limit_lb"].is_number()) {
    const double limitLb = options["weight_limit_lb"].get<double>();
    report["weight_limit_lb"] = limitLb;
    report["within_weight_limit"] = (totalMassLb <= limitLb);
    report["weight_margin_lb"] = limitLb - totalMassLb;
  }

  auto writeOptionalFile = [&](const char *key, const std::string& content) {
    if (options.contains(key) && options[key].is_string() && !options[key].get<std::string>().empty()) {
      const fs::path raw = fs::u8path(options[key].get<std::string>());
      const fs::path target = raw.is_absolute() ? raw : fs_absolute(base_dir / raw);
      std::error_code ec;
      if (!target.parent_path().empty()) fs::create_directories(target.parent_path(), ec);
      std::ofstream ofs(target, std::ios::binary);
      if (ofs.is_open()) {
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
        report[std::string(key) + "_written"] = target.generic_string();
      }
    }
  };
  writeOptionalFile("output_csv", csv.str());
  writeOptionalFile("output_markdown", md.str());

  return report;
}

nlohmann::json checkInterference(const ExtractedParts& parts, const nlohmann::json& options)
{
  const double minVolumeMm3 = options.value("min_volume_mm3", 1e-3);
  const double clearanceMm = std::max(0.0, options.value("clearance_mm", 0.0));

  std::unordered_set<std::string> partFilter;
  if (options.contains("parts") && options["parts"].is_array()) {
    for (const auto& p : options["parts"]) {
      if (p.is_string()) partFilter.insert(p.get<std::string>());
    }
  }

#ifdef ENABLE_MANIFOLD
  struct Active3D {
    const PartInstance *inst;
    std::shared_ptr<const ManifoldGeometry> mani;
  };
  std::vector<Active3D> active;
  for (const auto& inst : parts.instances) {
    if (inst.is_background || inst.exclude_from_collision) continue;
    if (!partFilter.empty() && partFilter.count(inst.part_name) == 0) continue;
    if (!inst.world_geom || inst.world_geom->isEmpty() || inst.world_geom->getDimension() != 3) continue;
    const auto mani = ManifoldUtils::createManifoldFromGeometry(inst.world_geom);
    if (mani && !mani->isEmpty()) {
      active.push_back({&inst, mani});
    }
  }

  nlohmann::json collisions = nlohmann::json::array();
  nlohmann::json clearanceViolations = nlohmann::json::array();
  size_t pairsBroadChecked = 0;

  for (size_t i = 0; i < active.size(); ++i) {
    for (size_t j = i + 1; j < active.size(); ++j) {
      const auto& a = active[i];
      const auto& b = active[j];
      if (!aabbOverlaps(a.inst->world_bbox, b.inst->world_bbox, clearanceMm)) {
        continue;
      }
      ++pairsBroadChecked;

      const manifold::Manifold overlap = a.mani->getManifold() ^ b.mani->getManifold();
      if (!overlap.IsEmpty()) {
        const double vol = overlap.Volume();
        if (vol > minVolumeMm3) {
          const auto ob = overlap.BoundingBox();
          BoundingBox obb(Vector3d(ob.min.x, ob.min.y, ob.min.z),
                          Vector3d(ob.max.x, ob.max.y, ob.max.z));
          const Vector3d ctr = obb.center();
          collisions.push_back({
            {"part_a", a.inst->part_name},
            {"instance_a", a.inst->instance_index},
            {"part_b", b.inst->part_name},
            {"instance_b", b.inst->instance_index},
            {"overlap_volume_mm3", vol},
            {"overlap_bbox_mm", bbox3dJson(obb)},
            {"overlap_center_mm", {ctr.x(), ctr.y(), ctr.z()}},
          });
          continue;
        }
      }

      if (clearanceMm > 0.0) {
        const auto minDist =
          computeMinClearanceMm(a.mani->getManifold(), a.inst->world_bbox, b.mani->getManifold(),
                                b.inst->world_bbox, clearanceMm);
        if (minDist && *minDist < clearanceMm) {
          clearanceViolations.push_back({
            {"part_a", a.inst->part_name},
            {"instance_a", a.inst->instance_index},
            {"part_b", b.inst->part_name},
            {"instance_b", b.inst->instance_index},
            {"min_distance_mm", *minDist},
            {"required_clearance_mm", clearanceMm},
          });
        }
      }
    }
  }

  return {
    {"ok", true},
    {"collision_free", collisions.empty() && clearanceViolations.empty()},
    {"checked_parts", active.size()},
    {"pairs_narrow_checked", pairsBroadChecked},
    {"min_volume_mm3", minVolumeMm3},
    {"clearance_mm", clearanceMm},
    {"collision_count", collisions.size()},
    {"collisions", std::move(collisions)},
    {"clearance_violation_count", clearanceViolations.size()},
    {"clearance_violations", std::move(clearanceViolations)},
    {"warnings", parts.warnings},
  };
#else
  (void)minVolumeMm3;
  (void)clearanceMm;
  return {{"ok", false}, {"error", "Interference checking requires Manifold backend"}};
#endif
}

nlohmann::json checkFramePerimeter(const ExtractedParts& parts,
                                   const std::shared_ptr<const Geometry>& root_geom,
                                   const nlohmann::json& options)
{
  double frameMinX = 0.0;
  double frameMaxX = 0.0;
  double frameMinY = 0.0;
  double frameMaxY = 0.0;
  bool hasFrame = false;

  if (options.contains("frame_min_mm") && options.contains("frame_max_mm") &&
      options["frame_min_mm"].is_array() && options["frame_min_mm"].size() == 2 &&
      options["frame_max_mm"].is_array() && options["frame_max_mm"].size() == 2) {
    frameMinX = options["frame_min_mm"][0].get<double>();
    frameMinY = options["frame_min_mm"][1].get<double>();
    frameMaxX = options["frame_max_mm"][0].get<double>();
    frameMaxY = options["frame_max_mm"][1].get<double>();
    hasFrame = true;
  } else {
    double wxMm = 0.0;
    double wyMm = 0.0;
    if (options.contains("frame_size_mm") && options["frame_size_mm"].is_array() &&
        options["frame_size_mm"].size() == 2) {
      wxMm = options["frame_size_mm"][0].get<double>();
      wyMm = options["frame_size_mm"][1].get<double>();
      hasFrame = true;
    } else if (options.contains("frame_size_in") && options["frame_size_in"].is_array() &&
               options["frame_size_in"].size() == 2) {
      wxMm = options["frame_size_in"][0].get<double>() * MM_PER_INCH;
      wyMm = options["frame_size_in"][1].get<double>() * MM_PER_INCH;
      hasFrame = true;
    }
    if (hasFrame) {
      const bool centered = options.value("centered", true);
      if (centered) {
        frameMinX = -wxMm * 0.5;
        frameMaxX = wxMm * 0.5;
        frameMinY = -wyMm * 0.5;
        frameMaxY = wyMm * 0.5;
      } else {
        frameMinX = 0.0;
        frameMaxX = wxMm;
        frameMinY = 0.0;
        frameMaxY = wyMm;
      }
    }
  }

  if (!hasFrame) {
    return {{"ok", false},
            {"error", "Specify frame_size_in, frame_size_mm, or frame_min_mm + frame_max_mm"}};
  }

  double maxExtMm = 0.0;
  if (options.contains("max_extension_mm") && options["max_extension_mm"].is_number()) {
    maxExtMm = options["max_extension_mm"].get<double>();
  } else if (options.contains("max_extension_in") && options["max_extension_in"].is_number()) {
    maxExtMm = options["max_extension_in"].get<double>() * MM_PER_INCH;
  }

  std::optional<double> maxHeightMm;
  if (options.contains("max_height_mm") && options["max_height_mm"].is_number()) {
    maxHeightMm = options["max_height_mm"].get<double>();
  } else if (options.contains("max_height_in") && options["max_height_in"].is_number()) {
    maxHeightMm = options["max_height_in"].get<double>() * MM_PER_INCH;
  }

  const double minZMm = options.value("min_z_mm", 0.0);
  const double extMinX = frameMinX - maxExtMm;
  const double extMaxX = frameMaxX + maxExtMm;
  const double extMinY = frameMinY - maxExtMm;
  const double extMaxY = frameMaxY + maxExtMm;

  BoundingBox assemblyBb;
  if (root_geom && !root_geom->isEmpty()) {
    assemblyBb = root_geom->getBoundingBox();
  } else {
    for (const auto& inst : parts.instances) {
      if (!inst.is_background && !inst.world_bbox.isEmpty()) assemblyBb.extend(inst.world_bbox);
    }
  }
  if (assemblyBb.isEmpty()) {
    return {{"ok", false}, {"error", "Cannot check frame perimeter: geometry is empty"}};
  }

  auto computeOverhang = [&](const BoundingBox& bb) {
    const double negX = std::max(0.0, frameMinX - bb.min().x());
    const double posX = std::max(0.0, bb.max().x() - frameMaxX);
    const double negY = std::max(0.0, frameMinY - bb.min().y());
    const double posY = std::max(0.0, bb.max().y() - frameMaxY);
    const double extNegX = std::max(0.0, extMinX - bb.min().x());
    const double extPosX = std::max(0.0, bb.max().x() - extMaxX);
    const double extNegY = std::max(0.0, extMinY - bb.min().y());
    const double extPosY = std::max(0.0, bb.max().y() - extMaxY);
    const double belowZ = std::max(0.0, minZMm - bb.min().z());
    const double aboveZ = maxHeightMm ? std::max(0.0, bb.max().z() - *maxHeightMm) : 0.0;
    return nlohmann::json{
      {"neg_x_mm", negX},         {"pos_x_mm", posX},        {"neg_y_mm", negY},
      {"pos_y_mm", posY},         {"ext_neg_x_mm", extNegX}, {"ext_pos_x_mm", extPosX},
      {"ext_neg_y_mm", extNegY},  {"ext_pos_y_mm", extPosY}, {"below_min_z_mm", belowZ},
      {"above_max_z_mm", aboveZ},
    };
  };

  const auto asmOh = computeOverhang(assemblyBb);
  const bool withinFrame =
    asmOh["neg_x_mm"].get<double>() <= 1e-6 && asmOh["pos_x_mm"].get<double>() <= 1e-6 &&
    asmOh["neg_y_mm"].get<double>() <= 1e-6 && asmOh["pos_y_mm"].get<double>() <= 1e-6;
  const bool withinExt =
    asmOh["ext_neg_x_mm"].get<double>() <= 1e-6 && asmOh["ext_pos_x_mm"].get<double>() <= 1e-6 &&
    asmOh["ext_neg_y_mm"].get<double>() <= 1e-6 && asmOh["ext_pos_y_mm"].get<double>() <= 1e-6;
  const bool aboveGround = asmOh["below_min_z_mm"].get<double>() <= 1e-6;
  const bool withinHeight = asmOh["above_max_z_mm"].get<double>() <= 1e-6;

  nlohmann::json partViolations = nlohmann::json::array();
  for (const auto& inst : parts.instances) {
    if (inst.is_background || inst.world_bbox.isEmpty()) continue;
    const auto oh = computeOverhang(inst.world_bbox);
    const bool pFrame = oh["neg_x_mm"].get<double>() <= 1e-6 && oh["pos_x_mm"].get<double>() <= 1e-6 &&
                        oh["neg_y_mm"].get<double>() <= 1e-6 && oh["pos_y_mm"].get<double>() <= 1e-6;
    const bool pExt =
      oh["ext_neg_x_mm"].get<double>() <= 1e-6 && oh["ext_pos_x_mm"].get<double>() <= 1e-6 &&
      oh["ext_neg_y_mm"].get<double>() <= 1e-6 && oh["ext_pos_y_mm"].get<double>() <= 1e-6;
    const bool pZ =
      oh["below_min_z_mm"].get<double>() <= 1e-6 && oh["above_max_z_mm"].get<double>() <= 1e-6;
    if (!pExt || !pZ || (!pFrame && maxExtMm == 0.0)) {
      partViolations.push_back({
        {"part_name", inst.part_name},
        {"instance_index", inst.instance_index},
        {"within_frame", pFrame},
        {"within_extension", pExt},
        {"within_z_limits", pZ},
        {"bbox_mm", bbox3dJson(inst.world_bbox)},
        {"overhang_mm", oh},
      });
    }
  }

  return {
    {"ok", true},
    {"compliant", withinExt && aboveGround && withinHeight},
    {"within_frame", withinFrame},
    {"within_extension", withinExt},
    {"above_ground", aboveGround},
    {"within_height", withinHeight},
    {"frame_bounds_mm", {{"min", {frameMinX, frameMinY}}, {"max", {frameMaxX, frameMaxY}}}},
    {"extension_bounds_mm", {{"min", {extMinX, extMinY}}, {"max", {extMaxX, extMaxY}}}},
    {"min_z_mm", minZMm},
    {"max_height_mm", maxHeightMm ? nlohmann::json(*maxHeightMm) : nlohmann::json(nullptr)},
    {"assembly_bbox_mm", bbox3dJson(assemblyBb)},
    {"overhang_mm", asmOh},
    {"overhang_in",
     {
       {"neg_x_in", asmOh["neg_x_mm"].get<double>() / MM_PER_INCH},
       {"pos_x_in", asmOh["pos_x_mm"].get<double>() / MM_PER_INCH},
       {"neg_y_in", asmOh["neg_y_mm"].get<double>() / MM_PER_INCH},
       {"pos_y_in", asmOh["pos_y_mm"].get<double>() / MM_PER_INCH},
       {"below_min_z_in", asmOh["below_min_z_mm"].get<double>() / MM_PER_INCH},
       {"above_max_z_in", asmOh["above_max_z_mm"].get<double>() / MM_PER_INCH},
     }},
    {"violations", std::move(partViolations)},
  };
}

nlohmann::json exportNamedParts(const ExtractedParts& parts, const fs::path& base_dir,
                                const std::string& source_name, const nlohmann::json& options)
{
  if (parts.instances.empty()) {
    return {{"ok", false}, {"error", "No part() modules found in model"}};
  }

  const std::string space =
    boost::algorithm::to_lower_copy(options.value("space", std::string("local")));
  if (space != "local" && space != "world") {
    return {{"ok", false}, {"error", "space must be 'local' or 'world'"}};
  }

  const bool perInstance = options.value("per_instance", false);
  const std::string prefix = options.value("prefix", std::string(""));
  const std::string processFilter =
    options.contains("process") && options["process"].is_string()
      ? boost::algorithm::to_lower_copy(options["process"].get<std::string>())
      : "";

  std::unordered_set<std::string> partFilter;
  if (options.contains("parts") && options["parts"].is_array()) {
    for (const auto& p : options["parts"]) {
      if (p.is_string()) partFilter.insert(p.get<std::string>());
    }
  }

  std::string fmtId = options.contains("format") && options["format"].is_string()
                        ? options["format"].get<std::string>()
                        : "binstl";
  boost::algorithm::to_lower(fmtId);
  if (fmtId == "stl") fmtId = "binstl";
  FileFormat fmt;
  if (!fileformat::fromIdentifier(fmtId, fmt)) {
    return {{"ok", false}, {"error", "Unknown export format '" + fmtId + "'"}};
  }
  const auto& fmtInfo = fileformat::info(fmt);
  const int expectedDim = fileformat::is3D(fmt) ? 3 : fileformat::is2D(fmt) ? 2 : 0;

  fs::path outDir;
  if (options.contains("out_dir") && options["out_dir"].is_string() &&
      !options["out_dir"].get<std::string>().empty()) {
    const fs::path raw = fs::u8path(options["out_dir"].get<std::string>());
    outDir = raw.is_absolute() ? raw : fs_absolute(base_dir / raw);
  } else {
    outDir = fs::temp_directory_path() / "openscad-parts";
  }
  std::error_code dirEc;
  fs::create_directories(outDir, dirEc);
  if (dirEc) {
    return {{"ok", false}, {"error", "Failed to create out_dir: " + dirEc.message()}};
  }

  std::vector<const PartInstance *> candidates;
  for (const auto& inst : parts.instances) {
    if (inst.is_background) continue;
    if (!partFilter.empty() && partFilter.count(inst.part_name) == 0) continue;
    if (!processFilter.empty() && boost::algorithm::to_lower_copy(inst.process) != processFilter)
      continue;
    candidates.push_back(&inst);
  }

  std::map<std::string, size_t> nameCounts;
  for (const auto *c : candidates) {
    ++nameCounts[c->part_name];
  }

  std::unordered_set<std::string> exportedLocalNames;
  std::map<std::string, size_t> seenIndex;
  nlohmann::json exports = nlohmann::json::array();
  bool allOk = true;

  for (const auto *inst : candidates) {
    if (space == "local" && !perInstance) {
      if (exportedLocalNames.count(inst->part_name) > 0) continue;
      exportedLocalNames.insert(inst->part_name);
    }

    const size_t occ = seenIndex[inst->part_name]++;
    const bool appendIdx = perInstance || (space == "world" && nameCounts[inst->part_name] > 1);
    const std::string fname = prefix + sanitizeToken(inst->part_name) +
                              (appendIdx ? ("_" + std::to_string(occ)) : "") + "." + fmtInfo.suffix;
    const fs::path outPath = outDir / fname;

    const auto geom = (space == "world") ? inst->world_geom : inst->local_geom;
    if (!geom || geom->isEmpty()) {
      allOk = false;
      exports.push_back({{"part_name", inst->part_name},
                         {"instance_index", inst->instance_index},
                         {"path", outPath.generic_string()},
                         {"ok", false},
                         {"error", "Part geometry is empty"}});
      continue;
    }
    if (expectedDim > 0 && static_cast<int>(geom->getDimension()) != expectedDim) {
      allOk = false;
      exports.push_back({{"part_name", inst->part_name},
                         {"instance_index", inst->instance_index},
                         {"path", outPath.generic_string()},
                         {"ok", false},
                         {"error", "Part dimension does not match format"}});
      continue;
    }

    Camera cam;
    CmdLineExportOptions exportOpts;
    ExportInfo exportInfo = createExportInfo(fmt, fmtInfo, source_name, &cam, exportOpts);
    const bool ok = exportFileByName(geom, outPath.generic_string(), exportInfo);
    if (!ok) allOk = false;

    exports.push_back({
      {"part_name", inst->part_name},
      {"instance_index", inst->instance_index},
      {"path", outPath.generic_string()},
      {"format", fmtInfo.identifier},
      {"ok", ok},
      {"metrics", (space == "world") ? inst->world_metrics : inst->local_metrics},
    });
  }

  return {
    {"ok", allOk},
    {"space", space},
    {"format", fmtInfo.identifier},
    {"count", exports.size()},
    {"exports", std::move(exports)},
    {"warnings", parts.warnings},
  };
}
